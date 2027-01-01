// The zoomed picture as mpv really draws it through the render API (vo_gpu, as the player): the crop shader with
// the zoom and pan compensated for it shows the same part of the frame as plain video-zoom / video-pan, and the
// rewritten Anime4K chain draws a picture there, not black. Shaders and view are set at runtime on a paused,
// loaded file, the way MpvCore applies a zoom. Needs OpenGL: skipped without a display (CI runs offscreen)
#include "VideoEnhance.h"
#include "VisibleCrop.h"
#include "testutil.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>
#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <atomic>
#include <clocale>
#include <memory>

using namespace mitemite;

namespace {

std::atomic<int> g_updates{0};
void onUpdate(void *) { ++g_updates; }
void *procAddress(void *, const char *name)
{
    return reinterpret_cast<void *>(QOpenGLContext::currentContext()->getProcAddress(name));
}

// Mean colour of a block of the image
QColor meanAt(const QImage &img, QRect r)
{
    double c[3] = {0, 0, 0};
    int n = 0;
    for (int y = r.top(); y <= r.bottom(); ++y)
        for (int x = r.left(); x <= r.right(); ++x) {
            const QRgb p = img.pixel(x, y);
            c[0] += qRed(p), c[1] += qGreen(p), c[2] += qBlue(p);
            ++n;
        }
    return QColor(int(c[0] / n), int(c[1] / n), int(c[2] / n));
}

int distance(QColor a, QColor b)
{
    return std::max({std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue())});
}

} // namespace

class TstRender : public QObject
{
    Q_OBJECT
    QTemporaryDir m_tmp;
    QString m_clip;
    QOpenGLContext m_gl;
    QOffscreenSurface m_surface;
    mpv_handle *m_mpv = nullptr;
    mpv_render_context *m_render = nullptr;
    std::unique_ptr<QOpenGLFramebufferObject> m_fbo;
    const QSize m_frame{640, 360};
    const QSize m_view{640, 360};

    void pump(int ms)
    {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < ms) {
            mpv_wait_event(m_mpv, 0.01);
            if (g_updates.exchange(0))
                draw();
        }
    }
    void draw()
    {
        mpv_render_context_update(m_render);
        mpv_opengl_fbo fbo{static_cast<int>(m_fbo->handle()), m_view.width(), m_view.height(), 0};
        int flip = 0;
        mpv_render_param p[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
                                {MPV_RENDER_PARAM_FLIP_Y, &flip},
                                {MPV_RENDER_PARAM_INVALID, nullptr}};
        mpv_render_context_render(m_render, p);
        m_gl.functions()->glFinish();
    }
    void set(const char *name, const QByteArray &value) { mpv_set_property_string(m_mpv, name, value.constData()); }
    // The shaders and view as MpvCore sets them, then what mpv draws
    QImage show(const QStringList &shaders, video::ZoomPan v)
    {
        set("glsl-shaders", shaders.join(u':').toUtf8());
        set("video-zoom", QByteArray::number(v.zoom, 'f', 6));
        set("video-pan-x", QByteArray::number(v.panX, 'f', 6));
        set("video-pan-y", QByteArray::number(v.panY, 'f', 6));
        pump(qEnvironmentVariableIntValue("MITEMITE_RENDER_WAIT") ?: 4000);
        draw();
        return m_fbo->toImage().mirrored(false, true);
    }
    QString write(const enhance::Shader &s)
    {
        const QString path = m_tmp.filePath(s.fileName);
        QFile f(path);
        return f.open(QIODevice::WriteOnly) && f.write(s.text) == s.text.size() ? path : QString();
    }

private slots:
    void initTestCase()
    {
        std::setlocale(LC_NUMERIC, "C");
        if (QGuiApplication::platformName() == u"offscreen" || !m_gl.create())
            QSKIP("no OpenGL here (run under a display, e.g. xvfb-run)");
        m_surface.setFormat(m_gl.format());
        m_surface.create();
        QVERIFY(m_gl.makeCurrent(&m_surface));
        // a gradient of four colours: every part of the frame has its own colour, so a wrong part shows
        m_clip = m_tmp.filePath("bars.mkv");
        QProcess ff;
        ff.start("ffmpeg", {"-v", "error", "-y", "-f", "lavfi", "-i",
                            "gradients=size=640x360:rate=24:duration=1:c0=0xff3030:c1=0x30ff30:c2=0x3030ff:c3=0xffff30:nb_colors=4:seed=7:speed=0", "-c:v", "libx264", "-preset", "ultrafast",
                            "-pix_fmt", "yuv420p", m_clip});
        if (!ff.waitForStarted(5000))
            QSKIP("ffmpeg not available to make a test video");
        QVERIFY(ff.waitForFinished(60000) && ff.exitCode() == 0);

        m_mpv = mpv_create();
        for (const auto &[k, v] : {std::pair{"vo", "libmpv"}, {"hwdec", "no"}, {"pause", "yes"}, {"audio", "no"},
                                   {"sub", "no"}, {"osd-level", "0"}, {"start", "0.5"}})
            mpv_set_option_string(m_mpv, k, v);
        QCOMPARE(mpv_initialize(m_mpv), 0);
        mpv_opengl_init_params gl{&procAddress, nullptr};
        mpv_render_param p[] = {{MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
                                {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
                                {MPV_RENDER_PARAM_INVALID, nullptr}};
        QCOMPARE(mpv_render_context_create(&m_render, m_mpv, p), 0);
        mpv_render_context_set_update_callback(m_render, &onUpdate, nullptr);
        m_fbo = std::make_unique<QOpenGLFramebufferObject>(m_view);
        const QByteArray path = m_clip.toUtf8();
        const char *cmd[] = {"loadfile", path.constData(), nullptr};
        QCOMPARE(mpv_command(m_mpv, cmd), 0);
        QElapsedTimer t;
        t.start();
        bool restarted = false;
        while (!restarted && t.elapsed() < 20000) {
            const mpv_event *e = mpv_wait_event(m_mpv, 0.01);
            restarted = e->event_id == MPV_EVENT_PLAYBACK_RESTART;
            if (g_updates.exchange(0))
                draw();
        }
        QVERIFY(restarted);
        pump(500);
    }
    void cleanupTestCase()
    {
        if (m_render)
            mpv_render_context_free(m_render);
        if (m_mpv)
            mpv_terminate_destroy(m_mpv);
    }

    void zoomedCropShowsTheSamePicture()
    {
        // 4x on the lower left of the view, as the shot does: the visible part, the crop around it and mpv's
        // compensated zoom, all from the functions MpvCore uses
        const video::ZoomPan view = video::zoomAt({}, 2, QPointF(m_view.width() * 0.25, m_view.height() * 0.75),
                                                  QSizeF(m_frame), QSizeF(m_view));
        const video::ViewRects visible = video::visibleRects(m_frame, QSizeF(m_frame), QSizeF(m_view), view);
        const QRect crop = crop::bake(visible.source, m_frame, crop::kPanMargin);
        QVERIFY(!crop.isEmpty());
        const video::ZoomPan mpvView = crop::compensate(view, crop, m_frame);

        const QImage plain = show({}, view);
        // the crop alone, then with the original saved and shown everywhere (X held in 对比)
        const QString cropFile = write(enhance::cropShader(crop));
        const QImage cropped = show({cropFile}, mpvView);
        const QImage held = show({cropFile, write(enhance::saveOriginal(enhance::Preset::Anime)),
                                  write(enhance::mixShader(enhance::Preset::Anime, 1.0, true))},
                                 mpvView);
        for (const QRect block : {QRect(40, 40, 24, 24), QRect(300, 160, 24, 24), QRect(560, 300, 24, 24)}) {
            const QColor want = meanAt(plain, block);
            QVERIFY2(want.value() > 20, "the plain zoom itself drew nothing");
            for (const QImage *img : {&cropped, &held}) {
                const QColor got = meanAt(*img, block);
                QVERIFY2(distance(want, got) < 24, qPrintable(QStringLiteral("block %1,%2: %3 vs %4")
                                                                   .arg(block.x()).arg(block.y())
                                                                   .arg(want.name(), got.name())));
            }
        }
    }

    void zoomedChainDrawsAPicture()
    {
        // the full Anime4K B chain, rewritten to follow the view, on the crop: a picture close to the plain zoom
        const video::ZoomPan view = video::zoomAt({}, 2, QPointF(m_view.width() * 0.25, m_view.height() * 0.75),
                                                  QSizeF(m_frame), QSizeF(m_view));
        const video::ViewRects visible = video::visibleRects(m_frame, QSizeF(m_frame), QSizeF(m_view), view);
        const QRect crop = crop::bake(visible.source, m_frame, crop::kPanMargin);
        const QImage plain = show({}, view);
        enhance::Target target{m_frame, m_view, enhance::bundledShaderDir()};
        target.viewScale = visible.scale;
        QByteArray chain;
        for (const auto &[k, v] : enhance::options(enhance::Preset::Anime, enhance::Level::Standard, target))
            if (k == "glsl-shaders")
                chain = v;
        QVERIFY(!chain.isEmpty());
        QStringList files{write(enhance::cropShader(crop))};
        for (const QString &s : QString::fromUtf8(chain).split(u':', Qt::SkipEmptyParts)) {
            QFile in(s);
            QVERIFY(in.open(QIODevice::ReadOnly));
            files << write({QStringLiteral("view-") + QFileInfo(s).fileName(), enhance::followView(in.readAll())});
        }
        const QImage enhanced = show(files, crop::compensate(view, crop, m_frame));
        int dark = 0;
        for (const QRect block : {QRect(40, 40, 24, 24), QRect(300, 160, 24, 24), QRect(560, 300, 24, 24)}) {
            const QColor want = meanAt(plain, block), got = meanAt(enhanced, block);
            dark += got.value() < 10;
            QVERIFY2(distance(want, got) < 40, qPrintable(QStringLiteral("block %1,%2: %3 vs %4")
                                                               .arg(block.x()).arg(block.y())
                                                               .arg(want.name(), got.name())));
        }
        QCOMPARE(dark, 0);
    }
};

int main(int argc, char **argv)
{
    // OpenGL needs a display; without one (CI) the offscreen platform makes the test skip. Mesa's llvmpipe now and
    // then leaves a paused frame black after a runtime glsl-shaders / video-zoom change (it happens with no
    // shaders at all, and never with softpipe): software GL here is softpipe, for a stable result
    if (qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    else if (qgetenv("QT_QPA_PLATFORM") == "offscreen")
        qputenv("QT_QPA_PLATFORM", "xcb");
    if (qEnvironmentVariableIsEmpty("GALLIUM_DRIVER"))
        qputenv("GALLIUM_DRIVER", "softpipe");
    QGuiApplication app(argc, argv);
    TstRender t;
    return QTest::qExec(&t, argc, argv);
}

#include "tst_render.moc"
