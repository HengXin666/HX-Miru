#include "Interpolation.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <dlfcn.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>

namespace mitemite::interp {

std::optional<Mode> parse(const QString &name)
{
    if (name == u"off")
        return Mode::Off;
    if (name == u"x2")
        return Mode::Double;
    if (name == u"display")
        return Mode::Display;
    return std::nullopt;
}

QString name(Mode mode)
{
    switch (mode) {
    case Mode::Double: return QStringLiteral("x2");
    case Mode::Display: return QStringLiteral("display");
    case Mode::Off: break;
    }
    return QStringLiteral("off");
}

QString modelLabel(Model model)
{
    return model == Model::Anime ? QStringLiteral("RIFE 4.6") : QStringLiteral("RIFE 4.25 lite");
}

double pixelRate(Model model)
{
    return model == Model::Anime ? 50e6 : 33e6;
}

namespace {

// pixels a second the source needs at m x, 0 when its size or frame rate is not known yet
double demand(QSize source, double sourceFps, int multiplier)
{
    return source.isEmpty() || sourceFps <= 0 ? 0 : sourceFps * (multiplier - 1) * double(source.width()) * source.height();
}

} // namespace

Model pick(Model preferred, QSize source, double sourceFps)
{
    const double need = demand(source, sourceFps, 2);
    if (preferred == Model::General && need > pixelRate(Model::General) && need <= pixelRate(Model::Anime))
        return Model::Anime;
    return preferred;
}

QList<int> ladder(Mode mode, double sourceFps, double displayFps, QSize source, Model model)
{
    if (mode == Mode::Off)
        return {};
    const double rate = pixelRate(model);
    if (demand(source, sourceFps, 2) > kHeadroom * rate)
        return {};
    int top = 2;
    // a 23.976 fps source on a 144 Hz screen is 6x; the small slack lets 59.94 Hz take 2x of 29.97 fps
    if (mode == Mode::Display && sourceFps > 0 && displayFps > 0)
        top = std::clamp(int(std::floor(displayFps / sourceFps + 0.02)), 2, kMaxMultiplier);
    QList<int> out;
    for (int m = top; m > 2; m /= 2)
        if (demand(source, sourceFps, m) <= rate)
            out << m;
    out << 2;
    return out;
}

namespace {

QString modelDir(Model model)
{
    // directory names as upstream ships them: the plugin reads the version (and its padding) from the path
    return model == Model::Anime ? QStringLiteral("rife-v4.6_ensembleFalse") : QStringLiteral("rife-v4.25-lite_ensembleFalse");
}

// mpv's %length% quoting keeps ':' ',' and '=' inside a sub-option value
QByteArray quoted(const QByteArray &v)
{
    return '%' + QByteArray::number(v.size()) + '%' + v;
}

} // namespace

std::optional<Bundle> bundled()
{
    // the vapoursynth filter is only in a libmpv linked to VSScript
    if (!dlsym(RTLD_DEFAULT, "getVSScriptAPI"))
        return std::nullopt;
    const QString root = QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/.."));
    Bundle b{root + QStringLiteral("/share/hx-mitemite/vs/interpolate.vpy"),
             root + QStringLiteral("/lib/vapoursynth/librife.so"), root + QStringLiteral("/share/hx-mitemite/vs/models")};
    for (const QString &f : {b.script, b.plugin, b.models + u'/' + modelDir(Model::Anime),
                             b.models + u'/' + modelDir(Model::General)})
        if (!QFileInfo::exists(f))
            return std::nullopt;
    return b;
}

QByteArray filter(const Bundle &bundle, Model model, int multiplier, QSize source)
{
    const QJsonObject params{{QStringLiteral("plugin"), bundle.plugin},
                             {QStringLiteral("model"), bundle.models + u'/' + modelDir(model)},
                             {QStringLiteral("factor"), multiplier},
                             // above 1080p the flow is estimated at half resolution, as RIFE's UHD mode intends
                             {QStringLiteral("uhd"), source.height() > 1080}};
    // RIFE needs the next source frame for every output frame, so keep a few more decoded frames queued. 4 frames
    // in flight, not one per core: on the bench 4.6 at 1080p ran 53 fps with 2-4, 41 with 32, and 4.25 lite ran out
    // of video memory with 32
    return QByteArray(kLabel) + ":vapoursynth=file=" + quoted(bundle.script.toUtf8()) + ":buffered-frames=" +
           QByteArray::number(std::max(8, 2 * multiplier)) + ":concurrent-frames=" +
           QByteArray::number(kConcurrentFrames) + ":user-data=" +
           quoted(QJsonDocument(params).toJson(QJsonDocument::Compact));
}

bool prepareRuntime()
{
    static std::once_flag once;
    static bool ready = false;
    std::call_once(once, [] {
        using IntFn = int (*)();
        using InitFn = void (*)(int);
        using HomeFn = void (*)(const wchar_t *);
        using SaveFn = void *(*)();
        const auto isInitialized = reinterpret_cast<IntFn>(dlsym(RTLD_DEFAULT, "Py_IsInitialized"));
        const auto initialize = reinterpret_cast<InitFn>(dlsym(RTLD_DEFAULT, "Py_InitializeEx"));
        const auto setHome = reinterpret_cast<HomeFn>(dlsym(RTLD_DEFAULT, "Py_SetPythonHome"));
        const auto saveThread = reinterpret_cast<SaveFn>(dlsym(RTLD_DEFAULT, "PyEval_SaveThread"));
        if (!isInitialized || !initialize || !setHome || !saveThread)
            return;
        if (isInitialized()) {
            ready = true;
            return;
        }
        // the AppImage's usr: lib/python3.X/os.py is the stdlib VapourSynth's module was built against
        const QString home = QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/.."));
        const QStringList stdlib = QDir(home + QStringLiteral("/lib")).entryList({QStringLiteral("python3.*")}, QDir::Dirs);
        if (stdlib.isEmpty() || !QFileInfo::exists(home + QStringLiteral("/lib/") + stdlib.first() + QStringLiteral("/os.py"))) {
            ready = true; // a host Python: VapourSynth starts it as usual
            return;
        }
        static const std::wstring homeW = home.toStdWString(); // Python keeps the pointer
        setHome(homeW.c_str());
        // no site (no user site-packages, no Debian sitecustomize) and no PYTHON* variables from the host
        for (const char *flag : {"Py_NoSiteFlag", "Py_IgnoreEnvironmentFlag", "Py_NoUserSiteDirectory"})
            if (auto *v = static_cast<int *>(dlsym(RTLD_DEFAULT, flag)))
                *v = 1;
        initialize(0); // no signal handlers: they belong to Qt
        saveThread();  // release the GIL; VapourSynth takes it from mpv's thread
        ready = true;
    });
    return ready;
}

bool Governor::overloaded(const Sample &s, double outputFps)
{
    if (!s.playing) {
        m_wasPlaying = false;
        return false;
    }
    // a new rung, a resume, a seek, or a new file (its counters start at 0): warm up again
    if (!m_started || !m_wasPlaying || s.drops < m_windowDrops) {
        m_started = true;
        m_wasPlaying = true;
        m_since = m_windowStart = s.time;
        m_windowDrops = s.drops;
        m_bad = 0;
        return false;
    }
    if (s.time - m_since < kWarmup) {
        m_windowStart = s.time;
        m_windowDrops = s.drops;
        return false;
    }
    const double span = s.time - m_windowStart;
    if (span < kWindow)
        return false;
    const bool bad = double(s.drops - m_windowDrops) > kDropShare * outputFps * span || std::abs(s.avsync) > kMaxAvsync;
    m_windowStart = s.time;
    m_windowDrops = s.drops;
    m_bad = bad ? m_bad + 1 : 0;
    if (m_bad < kBadWindows)
        return false;
    m_started = false; // the next rung warms up from scratch
    return true;
}

const char *Poll::name(Field field)
{
    static constexpr const char *kNames[kFields] = {"frame-drop-count", "decoder-frame-drop-count", "avsync",
                                                    "seeking",          "paused-for-cache",         "estimated-vf-fps"};
    return kNames[field];
}

void Poll::begin(double time)
{
    m_pending = kFields;
    m_stale = false;
    m_time = time;
    std::fill(std::begin(m_values), std::end(m_values), 0.0);
}

void Poll::cancel()
{
    m_stale = busy();
}

bool Poll::reply(int field, std::optional<double> value)
{
    if (!busy() || field < 0 || field >= kFields)
        return false;
    m_values[field] = value.value_or(0.0);
    if (--m_pending > 0)
        return false;
    return !std::exchange(m_stale, false);
}

Sample Poll::sample(bool hasFile, bool paused, bool eof) const
{
    Sample s;
    s.time = m_time;
    s.drops = qint64(m_values[Drops]) + qint64(m_values[DecoderDrops]);
    s.avsync = m_values[Avsync];
    s.playing = hasFile && !paused && m_values[Seeking] == 0 && m_values[PausedForCache] == 0 && !eof;
    return s;
}

} // namespace mitemite::interp
