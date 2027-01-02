#include "MpvItem.h"

#include "OpenTrace.h"

#include <QGuiApplication>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QPointer>
#include <QQuickOpenGLUtils>
#include <QQuickWindow>
#include <QScreen>

#include <mpv/render_gl.h>

#include <atomic>

namespace mitemite {
namespace {

// the player opens a file's external subtitles and audio with it; the headless cores (previews, tests) do not
MpvOptions playerOptions()
{
    MpvOptions o;
    o.externalTracks = true;
    return o;
}

void *getProcAddress(void *, const char *name)
{
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    return ctx ? reinterpret_cast<void *>(ctx->getProcAddress(name)) : nullptr;
}

// Lives on the render thread; owns the mpv render context and frees it before the handle goes away
class MpvRenderer : public QQuickFramebufferObject::Renderer
{
public:
    MpvRenderer(std::shared_ptr<mpv_handle> handle, MpvItem *item) : m_handle(std::move(handle)), m_item(item) {}

    ~MpvRenderer() override
    {
        if (m_ctx)
            mpv_render_context_free(m_ctx);
    }

    QOpenGLFramebufferObject *createFramebufferObject(const QSize &size) override
    {
        if (!m_ctx && m_handle)
            initContext();
        return new QOpenGLFramebufferObject(size);
    }

    void render() override
    {
        m_updateQueued = false;
        if (!m_ctx)
            return;
        // consume the update mpv signalled (and run work its VO queued for this thread) before drawing
        const bool frame = mpv_render_context_update(m_ctx) & MPV_RENDER_UPDATE_FRAME;
        QOpenGLFramebufferObject *fbo = framebufferObject();
        mpv_opengl_fbo target{static_cast<int>(fbo->handle()), fbo->width(), fbo->height(), 0};
        int flipY = 0; // an FBO wants GL orientation: the item shows it upright as is
        mpv_render_param params[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &target},
                                     {MPV_RENDER_PARAM_FLIP_Y, &flipY},
                                     {MPV_RENDER_PARAM_INVALID, nullptr}};
        mpv_render_context_render(m_ctx, params);
        QQuickOpenGLUtils::resetOpenGLState();
        // after file loaded: a restarted trace (a handed-over file) must not count the last file's frames
        if (frame && trace::seen("file loaded")) {
            trace::mark("first frame");
            if (trace::seen("glsl-shaders set"))
                trace::mark("first enhanced frame");
        }
    }

private:
    void initContext()
    {
        mpv_opengl_init_params gl{&getProcAddress, nullptr};
        const char *api = MPV_RENDER_API_TYPE_OPENGL;
        std::vector<mpv_render_param> params{{MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(api)},
                                             {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl}};
        // The native display lets VAAPI and VDPAU hand frames to GL without a copy
#if defined(QT_FEATURE_xcb) && QT_CONFIG(xcb)
        if (auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>())
            params.push_back({MPV_RENDER_PARAM_X11_DISPLAY, x11->display()});
#endif
#if defined(QT_FEATURE_wayland) && QT_CONFIG(wayland)
        if (auto *wl = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>())
            params.push_back({MPV_RENDER_PARAM_WL_DISPLAY, wl->display()});
#endif
        params.push_back({MPV_RENDER_PARAM_INVALID, nullptr});
        if (mpv_render_context_create(&m_ctx, m_handle.get(), params.data()) < 0) {
            qWarning("mpv: render context creation failed");
            m_ctx = nullptr;
            return;
        }
        mpv_render_context_set_update_callback(m_ctx, &MpvRenderer::onUpdate, this);
        trace::mark("render context");
        // a file loaded before this point would open without video, so the item loads only now
        QMetaObject::invokeMethod(
            qGuiApp,
            [item = m_item] {
                if (item)
                    item->onRendererReady();
            },
            Qt::QueuedConnection);
    }

    // From an mpv thread: ask the GUI thread for one repaint; repeats are folded until render() runs
    static void onUpdate(void *ctx)
    {
        auto *self = static_cast<MpvRenderer *>(ctx);
        if (self->m_updateQueued.exchange(true))
            return;
        QMetaObject::invokeMethod(
            qGuiApp,
            [item = self->m_item] {
                if (item)
                    item->update();
            },
            Qt::QueuedConnection);
    }

    std::shared_ptr<mpv_handle> m_handle;
    QPointer<MpvItem> m_item;
    mpv_render_context *m_ctx = nullptr;
    std::atomic_bool m_updateQueued{false};
};

} // namespace

MpvItem::MpvItem(QQuickItem *parent) : QQuickFramebufferObject(parent), m_core(new MpvCore(playerOptions(), this))
{
    trace::mark("player created"); // QML 的播放页和 mpv_initialize
    forwardSignals();
}

MpvItem::~MpvItem() = default;

void MpvItem::requireOpenGL()
{
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
}

QQuickFramebufferObject::Renderer *MpvItem::createRenderer() const
{
    // Runs on the render thread while the GUI thread is blocked, so taking the QPointer here is safe
    return new MpvRenderer(m_core->handle(), const_cast<MpvItem *>(this));
}

void MpvItem::setPath(const QString &path)
{
    if (path == m_path)
        return;
    m_path = path;
    trace::mark("player path");
    emit pathChanged();
    if (path.isEmpty())
        m_core->stop();
    else if (m_rendererReady)
        m_core->load(path);
    else
        update(); // the first frame creates the render context, then onRendererReady() loads
}

void MpvItem::onRendererReady()
{
    if (m_rendererReady)
        return;
    m_rendererReady = true;
    if (!m_path.isEmpty())
        m_core->load(m_path);
}

void MpvItem::seek(double seconds, bool relative, bool exact)
{
    m_core->seek(seconds, relative, exact);
}

void MpvItem::stop()
{
    m_core->stop();
}

void MpvItem::setEnhance(const QString &preset)
{
    if (const auto p = enhance::parse(preset))
        m_core->setEnhance(*p);
}

void MpvItem::setAudioFx(const QString &preset)
{
    if (const auto p = audiofx::parse(preset))
        m_core->setAudioFx(*p);
}

void MpvItem::setEnhanceLevel(const QString &level)
{
    if (const auto l = enhance::parseLevel(level))
        m_core->setEnhanceLevel(*l);
}

void MpvItem::setInterpolation(const QString &mode)
{
    if (const auto m = interp::parse(mode))
        m_core->setInterpolation(*m);
}

void MpvItem::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickFramebufferObject::itemChange(change, value);
    if (change != ItemSceneChange)
        return;
    disconnect(m_screenConnection);
    if (value.window) {
        m_screenConnection = connect(value.window, &QWindow::screenChanged, this, &MpvItem::trackScreen);
        trackScreen();
    }
}

void MpvItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickFramebufferObject::geometryChange(newGeometry, oldGeometry);
    m_core->setViewSize(newGeometry.size() * devicePixelRatio());
    updateCompare(m_core->compare()); // the split stays at the same item x
}

double MpvItem::devicePixelRatio() const
{
    return window() ? window()->effectiveDevicePixelRatio() : 1.0;
}

void MpvItem::updateCompare(MpvCore::Compare c)
{
    c.viewX = m_compareX * devicePixelRatio();
    if (c == m_core->compare())
        return;
    m_core->setCompare(c);
    emit compareChanged();
}

void MpvItem::setCompare(bool on)
{
    MpvCore::Compare c = m_core->compare();
    c.on = on;
    updateCompare(c);
}

void MpvItem::setCompareX(double x)
{
    if (x == m_compareX)
        return;
    m_compareX = x;
    updateCompare(m_core->compare());
    emit compareChanged();
}

void MpvItem::setCompareSwap(bool swap)
{
    MpvCore::Compare c = m_core->compare();
    c.originalLeft = !swap;
    updateCompare(c);
}

void MpvItem::setShowOriginal(bool on)
{
    MpvCore::Compare c = m_core->compare();
    c.holdOriginal = on;
    updateCompare(c);
}

// The preset picks its shaders for the picture at fullscreen on this screen, 补帧 its multiple by the refresh rate
void MpvItem::trackScreen()
{
    const QScreen *s = window() ? window()->screen() : nullptr;
    if (!s)
        return;
    const QSize px = (QSizeF(s->size()) * s->devicePixelRatio()).toSize();
    m_core->setEnhanceScreen(px, s->refreshRate());
    m_core->setViewSize(size() * devicePixelRatio());
}

QVariantList MpvItem::effects() const
{
    QVariantList out;
    for (const effects::Status &s : m_core->effects())
        out.append(QVariantMap{{QStringLiteral("key"), effects::key(s.effect)},
                               {QStringLiteral("state"), effects::name(s.state)},
                               {QStringLiteral("text"), s.text}});
    return out;
}

void MpvItem::forwardSignals()
{
    connect(m_core, &MpvCore::pathChanged, this, [this] {
        // A playlist or redirect may switch files on its own
        if (!m_core->path().isEmpty() && m_core->path() != m_path) {
            m_path = m_core->path();
            emit pathChanged();
        }
    });
    connect(m_core, &MpvCore::pausedChanged, this, &MpvItem::pausedChanged);
    connect(m_core, &MpvCore::positionChanged, this, &MpvItem::positionChanged);
    connect(m_core, &MpvCore::durationChanged, this, &MpvItem::durationChanged);
    connect(m_core, &MpvCore::volumeChanged, this, &MpvItem::volumeChanged);
    connect(m_core, &MpvCore::mutedChanged, this, &MpvItem::mutedChanged);
    connect(m_core, &MpvCore::speedChanged, this, &MpvItem::speedChanged);
    connect(m_core, &MpvCore::hwdecChanged, this, &MpvItem::hwdecChanged);
    connect(m_core, &MpvCore::hwdecCurrentChanged, this, &MpvItem::hwdecCurrentChanged);
    connect(m_core, &MpvCore::mediaTitleChanged, this, &MpvItem::mediaTitleChanged);
    connect(m_core, &MpvCore::eofReachedChanged, this, &MpvItem::eofReachedChanged);
    connect(m_core, &MpvCore::subtitleDelayChanged, this, &MpvItem::subtitleDelayChanged);
    connect(m_core, &MpvCore::tracksChanged, this, &MpvItem::tracksChanged);
    connect(m_core, &MpvCore::chaptersChanged, this, &MpvItem::chaptersChanged);
    connect(m_core, &MpvCore::bufferedRangesChanged, this, &MpvItem::bufferedRangesChanged);
    connect(m_core, &MpvCore::videoSizeChanged, this, &MpvItem::videoSizeChanged);
    connect(m_core, &MpvCore::enhanceChanged, this, &MpvItem::enhanceChanged);
    connect(m_core, &MpvCore::audioFxChanged, this, &MpvItem::audioFxChanged);
    connect(m_core, &MpvCore::effectsChanged, this, &MpvItem::effectsChanged);
    connect(m_core, &MpvCore::interpolationFellBack, this, &MpvItem::interpolationFellBack);
    connect(m_core, &MpvCore::qualityBannerChanged, this, &MpvItem::qualityBannerChanged);
    connect(m_core, &MpvCore::fileLoaded, this, &MpvItem::fileLoaded);
    connect(m_core, &MpvCore::playbackErrorChanged, this, &MpvItem::playbackErrorChanged);
    connect(m_core, &MpvCore::endFile, this, &MpvItem::endFile);
    connect(m_core, &MpvCore::errorOccurred, this, &MpvItem::errorOccurred);
}

} // namespace mitemite
