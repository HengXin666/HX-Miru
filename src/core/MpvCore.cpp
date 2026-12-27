#include "MpvCore.h"

#include "MpvNode.h"

#include <QDir>
#include <QFile>
#include <QVariantMap>

#include <mpv/client.h>

#include <algorithm>
#include <clocale>
#include <cmath>

namespace miru {
namespace {

enum Prop : quint64 {
    PPath = 1,
    PPause,
    PTimePos,
    PDuration,
    PVolume,
    PMute,
    PSpeed,
    PHwdec,
    PHwdecCurrent,
    PMediaTitle,
    PEof,
    PTrackList,
    PChapterList,
    PCacheState,
    PDWidth,
    PDHeight,
    PAudioChannels,
    PContainerFps
};

struct Observed
{
    Prop id;
    const char *name;
    mpv_format format;
};

constexpr Observed kObserved[] = {
    {PPath, "path", MPV_FORMAT_STRING},
    {PPause, "pause", MPV_FORMAT_FLAG},
    {PTimePos, "time-pos", MPV_FORMAT_DOUBLE},
    {PDuration, "duration", MPV_FORMAT_DOUBLE},
    {PVolume, "volume", MPV_FORMAT_DOUBLE},
    {PMute, "mute", MPV_FORMAT_FLAG},
    {PSpeed, "speed", MPV_FORMAT_DOUBLE},
    {PHwdec, "hwdec", MPV_FORMAT_STRING},
    {PHwdecCurrent, "hwdec-current", MPV_FORMAT_STRING},
    {PMediaTitle, "media-title", MPV_FORMAT_STRING},
    {PEof, "eof-reached", MPV_FORMAT_FLAG},
    {PTrackList, "track-list", MPV_FORMAT_NODE},
    {PChapterList, "chapter-list", MPV_FORMAT_NODE},
    {PCacheState, "demuxer-cache-state", MPV_FORMAT_NODE},
    {PDWidth, "dwidth", MPV_FORMAT_INT64},
    {PDHeight, "dheight", MPV_FORMAT_INT64},
    {PAudioChannels, "audio-params/channel-count", MPV_FORMAT_INT64},
    {PContainerFps, "container-fps", MPV_FORMAT_DOUBLE},
};

void setOpt(mpv_handle *h, const char *name, const QString &value)
{
    if (mpv_set_option_string(h, name, value.toUtf8().constData()) < 0)
        qWarning("mpv: cannot set %s=%s", name, qPrintable(value));
}

QVariantMap trackEntry(const QVariantMap &t)
{
    QString label = t.value(QStringLiteral("title")).toString();
    const QString lang = t.value(QStringLiteral("lang")).toString();
    if (label.isEmpty())
        label = lang;
    if (label.isEmpty())
        label = QStringLiteral("#") + t.value(QStringLiteral("id")).toString();
    else if (!lang.isEmpty() && label != lang)
        label += QStringLiteral(" [") + lang + u']';
    return {{QStringLiteral("id"), t.value(QStringLiteral("id"))},
            {QStringLiteral("label"), label},
            {QStringLiteral("title"), t.value(QStringLiteral("title"))},
            {QStringLiteral("lang"), lang},
            {QStringLiteral("codec"), t.value(QStringLiteral("codec"))},
            {QStringLiteral("selected"), t.value(QStringLiteral("selected")).toBool()},
            {QStringLiteral("external"), t.value(QStringLiteral("external")).toBool()},
            {QStringLiteral("default"), t.value(QStringLiteral("default")).toBool()},
            {QStringLiteral("forced"), t.value(QStringLiteral("forced")).toBool()}};
}

QString endReason(int reason)
{
    switch (reason) {
    case MPV_END_FILE_REASON_EOF: return QStringLiteral("eof");
    case MPV_END_FILE_REASON_STOP: return QStringLiteral("stop");
    case MPV_END_FILE_REASON_QUIT: return QStringLiteral("quit");
    case MPV_END_FILE_REASON_ERROR: return QStringLiteral("error");
    default: return QStringLiteral("redirect");
    }
}

} // namespace

QString miruStateDir()
{
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty() || !QDir::isAbsolutePath(base))
        base = QDir::homePath() + QStringLiteral("/.local/state");
    return base + QStringLiteral("/hx-miru");
}

QString miruConfigDir()
{
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty() || !QDir::isAbsolutePath(base))
        base = QDir::homePath() + QStringLiteral("/.config");
    return base + QStringLiteral("/hx-miru");
}

QList<std::pair<QByteArray, QByteArray>> parseMpvConf(const QString &text)
{
    QList<std::pair<QByteArray, QByteArray>> out;
    for (QString line : text.split(u'\n')) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(u'#'))
            continue;
        const qsizetype eq = line.indexOf(u'=');
        QString key = (eq < 0 ? line : line.left(eq)).trimmed();
        QString value = eq < 0 ? QStringLiteral("yes") : line.mid(eq + 1).trimmed();
        if (key.startsWith(QLatin1String("--")))
            key = key.mid(2);
        if (value.size() >= 2 && (value.front() == u'"' || value.front() == u'\'') && value.back() == value.front())
            value = value.mid(1, value.size() - 2);
        if (!key.isEmpty())
            out.append({key.toUtf8(), value.toUtf8()});
    }
    return out;
}

MpvCore::MpvCore(const MpvOptions &options, QObject *parent) : QObject(parent)
{
    // libmpv refuses to start under a locale whose decimal point is not '.'
    std::setlocale(LC_NUMERIC, "C");
    initHandle(options);
    connect(&m_interpTimer, &QTimer::timeout, this, &MpvCore::sampleInterpolation);
}

MpvCore::~MpvCore()
{
    if (m_handle)
        mpv_set_wakeup_callback(m_handle.get(), nullptr, nullptr);
}

void MpvCore::initHandle(const MpvOptions &o)
{
    mpv_handle *raw = mpv_create();
    if (!raw) {
        qWarning("mpv: mpv_create failed");
        return;
    }
    // mpv_terminate_destroy writes watch_later when save-position-on-quit is on
    std::shared_ptr<mpv_handle> h(raw, [](mpv_handle *p) { mpv_terminate_destroy(p); });
    const QString state = o.stateDir.isEmpty() ? miruStateDir() : o.stateDir;
    QDir().mkpath(state + QStringLiteral("/watch_later"));
    // Defaults before init, so the user's mpv.conf can override them
    setOpt(raw, "config", o.loadUserConfig && !o.headless ? QStringLiteral("yes") : QStringLiteral("no"));
    if (!o.configDir.isEmpty())
        setOpt(raw, "config-dir", o.configDir);
    setOpt(raw, "hwdec", o.hwdec);
    setOpt(raw, "sub-auto", QStringLiteral("fuzzy"));
    // without a default-flagged track or an slang match mpv would leave the only subtitle track off
    setOpt(raw, "subs-fallback", QStringLiteral("yes"));
    setOpt(raw, "keep-open", QStringLiteral("yes"));
    setOpt(raw, "idle", QStringLiteral("yes"));
    setOpt(raw, "save-position-on-quit", o.headless ? QStringLiteral("no") : QStringLiteral("yes"));
    setOpt(raw, "watch-later-dir", state + QStringLiteral("/watch_later"));
    if (o.headless)
        setOpt(raw, "ao", QStringLiteral("null"));
    if (mpv_initialize(raw) < 0) {
        qWarning("mpv: mpv_initialize failed");
        return;
    }
    if (!o.headless) {
        QFile extra(o.extraConfig.isEmpty() ? miruConfigDir() + QStringLiteral("/mpv.conf") : o.extraConfig);
        if (extra.open(QIODevice::ReadOnly | QIODevice::Text)) {
            for (const auto &[name, value] : parseMpvConf(QString::fromUtf8(extra.readAll())))
                if (mpv_set_property_string(raw, name.constData(), value.constData()) < 0)
                    qWarning("mpv: %s: cannot set %s=%s", qPrintable(extra.fileName()), name.constData(), value.constData());
        }
    }
    // Enforced after the config files: rendering goes through us, the picture keeps its aspect (letterboxed in
    // any window shape), ASS keeps its own styling, no mpv UI or keys
    for (const auto &[name, value] :
         {std::pair{"vo", o.headless ? "null" : "libmpv"}, std::pair{"keepaspect", "yes"}, std::pair{"sub-ass-override", "no"},
          std::pair{"input-default-bindings", "no"}, std::pair{"input-vo-keyboard", "no"}, std::pair{"osc", "no"}})
        mpv_set_property_string(raw, name, value);
    // Lifting subtitles above the player bar: sub-ass-override=scale lets libass take sub-pos (its line position,
    // which only moves bottom-aligned events up; signs, \pos and styling stay as authored) and sub-scale, so it
    // is used only while sub-scale is 1. At sub-pos=100 it renders the same pixels as "no".
    double subScale = 1.0;
    mpv_get_property(raw, "sub-scale", MPV_FORMAT_DOUBLE, &subScale);
    if (!o.headless && std::abs(subScale - 1.0) < 1e-6) {
        mpv_set_property_string(raw, "sub-ass-override", "scale");
        mpv_set_property_string(raw, "sub-pos", "100");
        m_subLift = true;
    }
    mpv_request_log_messages(raw, "warn");
    m_handle = std::move(h);
    observeAll();
    mpv_set_wakeup_callback(raw, &MpvCore::onWakeup, this);
}

void MpvCore::observeAll()
{
    for (const Observed &o : kObserved)
        mpv_observe_property(m_handle.get(), o.id, o.name, o.format);
}

void MpvCore::onWakeup(void *ctx)
{
    // From an mpv thread: queue one drain at a time on the GUI thread
    auto *self = static_cast<MpvCore *>(ctx);
    if (!self->m_wakeupQueued.exchange(true))
        QMetaObject::invokeMethod(self, &MpvCore::drainEvents, Qt::QueuedConnection);
}

void MpvCore::drainEvents()
{
    m_wakeupQueued = false;
    if (!m_handle)
        return;
    while (true) {
        const mpv_event *ev = mpv_wait_event(m_handle.get(), 0);
        if (!ev || ev->event_id == MPV_EVENT_NONE)
            break;
        handleEvent(ev);
    }
}

void MpvCore::handleEvent(const mpv_event *ev)
{
    switch (ev->event_id) {
    case MPV_EVENT_PROPERTY_CHANGE: {
        const auto *p = static_cast<const mpv_event_property *>(ev->data);
        handleProperty(ev->reply_userdata, p->format == MPV_FORMAT_NONE ? nullptr : p->data);
        break;
    }
    case MPV_EVENT_FILE_LOADED: emit fileLoaded(); break;
    case MPV_EVENT_END_FILE: {
        const auto *e = static_cast<const mpv_event_end_file *>(ev->data);
        if (e->reason == MPV_END_FILE_REASON_ERROR)
            emit errorOccurred(QString::fromUtf8(mpv_error_string(e->error)));
        emit endFile(endReason(e->reason));
        break;
    }
    case MPV_EVENT_LOG_MESSAGE: {
        const auto *m = static_cast<const mpv_event_log_message *>(ev->data);
        qWarning("mpv[%s] %s", m->prefix, QByteArray(m->text).trimmed().constData());
        // the filter could not start (no Vulkan device, the script failed): no point retrying lower rungs
        if (m->log_level <= MPV_LOG_LEVEL_ERROR && qstrcmp(m->prefix, "vapoursynth") == 0 && interpolationMultiplier() > 0) {
            m_interpRung = int(m_interpLadder.size());
            m_interpNote = QStringLiteral("补帧启动失败");
            applyEnhance();
            emit enhanceChanged();
            emit interpolationFellBack(QStringLiteral("补帧启动失败, 已关闭"));
        }
        break;
    }
    default: break;
    }
}

void MpvCore::handleProperty(quint64 id, const void *data)
{
    const auto str = [data] { return data ? QString::fromUtf8(*static_cast<char *const *>(data)) : QString(); };
    const auto flag = [data] { return data && *static_cast<const int *>(data) != 0; };
    const auto dbl = [data] { return data ? *static_cast<const double *>(data) : 0.0; };
    const auto node = [data] { return nodeToVariant(static_cast<const mpv_node *>(data)); };
    switch (Prop(id)) {
    case PPath:
        m_path = str();
        emit pathChanged();
        break;
    case PPause:
        m_paused = flag();
        emit pausedChanged();
        break;
    case PTimePos:
        m_position = dbl();
        emit positionChanged();
        break;
    case PDuration:
        m_duration = dbl();
        emit durationChanged();
        break;
    case PVolume:
        m_volume = dbl();
        emit volumeChanged();
        break;
    case PMute:
        m_muted = flag();
        emit mutedChanged();
        break;
    case PSpeed:
        m_speed = data ? dbl() : 1.0;
        emit speedChanged();
        break;
    case PHwdec:
        m_hwdec = str();
        emit hwdecChanged();
        break;
    case PHwdecCurrent:
        m_hwdecCurrent = str();
        emit hwdecCurrentChanged();
        break;
    case PMediaTitle:
        m_mediaTitle = str();
        emit mediaTitleChanged();
        break;
    case PEof:
        m_eof = flag();
        emit eofReachedChanged();
        break;
    case PTrackList: setTracks(node().toList()); break;
    case PChapterList:
        m_chapters = node().toList();
        emit chaptersChanged();
        break;
    case PAudioChannels: {
        const int n = data ? int(*static_cast<const qint64 *>(data)) : 0;
        if (n > 0 && n != m_audioChannels) { // between files it goes to 0: keep the last count, no flicker
            m_audioChannels = n;
            if (updateAudioFxInfo())
                emit audioFxChanged();
        }
        break;
    }
    case PDWidth:
    case PDHeight: {
        const qint64 v = data ? *static_cast<const qint64 *>(data) : 0;
        QSize s = m_videoSize;
        if (Prop(id) == PDWidth)
            s.setWidth(int(v));
        else
            s.setHeight(int(v));
        if (s != m_videoSize) {
            m_videoSize = s;
            emit videoSizeChanged();
            if (!s.isEmpty() && s != m_enhanceTarget.source) {
                // between files the shaders stay, no recompile for a same-size next file; a new size gets 补帧's
                // full ladder again
                m_enhanceTarget.source = s;
                resetInterpolation();
            }
            if (!s.isEmpty() && applyEnhance())
                emit enhanceChanged();
        }
        break;
    }
    case PContainerFps:
        if (data && dbl() > 0 && std::abs(dbl() - m_enhanceTarget.sourceFps) > 0.01) {
            m_enhanceTarget.sourceFps = dbl();
            if (m_interp == interp::Mode::Display && applyEnhance())
                emit enhanceChanged();
        }
        break;
    case PCacheState:
        m_buffered = node().toMap().value(QStringLiteral("seekable-ranges")).toList();
        emit bufferedRangesChanged();
        break;
    }
}

void MpvCore::setTracks(const QVariantList &list)
{
    m_audioTracks.clear();
    m_subtitleTracks.clear();
    m_videoTracks.clear();
    for (const QVariant &v : list) {
        const QVariantMap t = v.toMap();
        const QString type = t.value(QStringLiteral("type")).toString();
        QVariantList *target = type == u"audio"   ? &m_audioTracks
                               : type == u"sub"   ? &m_subtitleTracks
                               : type == u"video" ? &m_videoTracks
                                                  : nullptr;
        if (target)
            target->append(trackEntry(t));
    }
    emit tracksChanged();
}

void MpvCore::command(const QStringList &args)
{
    if (!m_handle || args.isEmpty())
        return;
    QList<QByteArray> utf8;
    utf8.reserve(args.size());
    std::vector<const char *> argv;
    for (const QString &a : args)
        argv.push_back(utf8.emplace_back(a.toUtf8()).constData());
    argv.push_back(nullptr);
    mpv_command_async(m_handle.get(), 0, argv.data());
}

void MpvCore::setPropertyString(const QString &name, const QString &value)
{
    if (!m_handle)
        return;
    const QByteArray v = value.toUtf8();
    const char *s = v.constData();
    mpv_set_property_async(m_handle.get(), 0, name.toUtf8().constData(), MPV_FORMAT_STRING, &s);
}

void MpvCore::load(const QString &path)
{
    if (!m_path.isEmpty())
        command({QStringLiteral("write-watch-later-config")});
    command({QStringLiteral("loadfile"), path, QStringLiteral("replace")});
}

void MpvCore::stop()
{
    if (!m_path.isEmpty())
        command({QStringLiteral("write-watch-later-config")});
    command({QStringLiteral("stop")});
}

void MpvCore::setSubtitleLift(double fraction)
{
    if (!m_subLift)
        return;
    // libass line position in percent of the video height, 100 = as authored
    const int pos = int(std::lround(100.0 - std::clamp(fraction, 0.0, 0.5) * 100.0));
    if (pos == m_subPos)
        return;
    m_subPos = pos;
    setPropertyString(QStringLiteral("sub-pos"), QString::number(pos));
}

void MpvCore::setPaused(bool on)
{
    setPropertyString(QStringLiteral("pause"), on ? QStringLiteral("yes") : QStringLiteral("no"));
}

void MpvCore::seek(double seconds, bool relative, bool exact)
{
    const QString mode = QString(relative ? QStringLiteral("relative") : QStringLiteral("absolute")) +
                         (exact ? QStringLiteral("+exact") : QStringLiteral("+keyframes"));
    command({QStringLiteral("seek"), QString::number(seconds, 'f', 3), mode});
}

void MpvCore::setVolume(double v)
{
    setPropertyString(QStringLiteral("volume"), QString::number(std::clamp(v, 0.0, 150.0), 'f', 1));
}

void MpvCore::setMuted(bool on)
{
    setPropertyString(QStringLiteral("mute"), on ? QStringLiteral("yes") : QStringLiteral("no"));
}

void MpvCore::setSpeed(double s)
{
    setPropertyString(QStringLiteral("speed"), QString::number(std::clamp(s, 0.01, 100.0), 'f', 3));
}

void MpvCore::setHwdec(const QString &mode)
{
    setPropertyString(QStringLiteral("hwdec"), mode);
}

void MpvCore::stepFrame(bool backwards)
{
    command({backwards ? QStringLiteral("frame-back-step") : QStringLiteral("frame-step")});
}

void MpvCore::selectTrack(const QString &type, int id)
{
    const QString prop = type == u"audio"   ? QStringLiteral("aid")
                         : type == u"video" ? QStringLiteral("vid")
                                            : QStringLiteral("sid");
    setPropertyString(prop, id < 0 ? QStringLiteral("no") : QString::number(id));
}

void MpvCore::addSubtitle(const QString &file, bool select)
{
    command({QStringLiteral("sub-add"), file, select ? QStringLiteral("select") : QStringLiteral("auto")});
}

void MpvCore::setEnhance(enhance::Preset preset)
{
    if (preset == m_enhance)
        return;
    m_enhance = preset;
    applyEnhance();
    emit enhanceChanged();
}

void MpvCore::setEnhanceLevel(enhance::Level level)
{
    if (level == m_level)
        return;
    m_level = level;
    applyEnhance();
    emit enhanceChanged();
}

void MpvCore::setEnhanceScreen(QSize screen, double refreshRate)
{
    if (screen == m_enhanceTarget.screen && std::abs(refreshRate - m_enhanceTarget.displayFps) < 0.01)
        return;
    m_enhanceTarget.screen = screen;
    m_enhanceTarget.displayFps = refreshRate;
    if (applyEnhance())
        emit enhanceChanged();
}

void MpvCore::setInterpolation(interp::Mode mode)
{
    // picking a mode again is how the user asks for another try after a fallback
    m_interp = mode;
    resetInterpolation();
    applyEnhance();
    emit enhanceChanged();
}

int MpvCore::interpolationMultiplier() const
{
    if (m_interp == interp::Mode::Off || !m_interpBundle || m_interpRung >= m_interpLadder.size())
        return 0;
    return m_interpLadder.at(m_interpRung);
}

void MpvCore::resetInterpolation()
{
    m_interpRung = 0;
    m_interpNote.clear();
    m_governor.restart();
}

// Once a second while 补帧 runs: two bad windows after the warm-up and it goes down a rung
void MpvCore::sampleInterpolation()
{
    const int multiplier = interpolationMultiplier();
    if (!m_handle || multiplier == 0)
        return;
    mpv_handle *h = m_handle.get();
    const auto i64 = [h](const char *name) {
        int64_t v = 0;
        mpv_get_property(h, name, MPV_FORMAT_INT64, &v);
        return qint64(v);
    };
    const auto flag = [h](const char *name) {
        int v = 0;
        mpv_get_property(h, name, MPV_FORMAT_FLAG, &v);
        return v != 0;
    };
    double avsync = 0;
    mpv_get_property(h, "avsync", MPV_FORMAT_DOUBLE, &avsync);
    interp::Sample s;
    s.time = m_clock.elapsed() / 1000.0;
    s.drops = i64("frame-drop-count") + i64("decoder-frame-drop-count");
    s.avsync = avsync;
    s.playing = !m_path.isEmpty() && !flag("pause") && !flag("seeking") && !flag("paused-for-cache") && !m_eof;
    const double fps = (m_enhanceTarget.sourceFps > 0 ? m_enhanceTarget.sourceFps : 24.0) * multiplier;
    if (m_governor.overloaded(s, fps))
        stepDownInterpolation(QStringLiteral("显卡跟不上"));
}

void MpvCore::stepDownInterpolation(const QString &reason)
{
    ++m_interpRung;
    m_interpNote = reason;
    applyEnhance();
    emit enhanceChanged();
    const int next = interpolationMultiplier();
    emit interpolationFellBack(next ? reason + QStringLiteral(", 补帧降到 ×") + QString::number(next)
                                    : reason + QStringLiteral(", 已关闭补帧"));
}

bool MpvCore::applyEnhance()
{
    if (!m_handle)
        return false;
    mpv_handle *h = m_handle.get();
    if (m_enhanceBase.isEmpty()) {
        for (const char *key : enhance::kManaged) {
            char *v = mpv_get_property_string(h, key);
            m_enhanceBase.insert(key, v ? QByteArray(v) : QByteArray());
            mpv_free(v);
        }
        m_enhanceApplied = m_enhanceBase;
    }
    QHash<QByteArray, QByteArray> want = m_enhanceBase;
    for (const auto &[key, value] : enhance::options(m_enhance, m_level, m_enhanceTarget))
        want.insert(key, value);
    m_interpLadder = interp::ladder(m_interp, m_enhanceTarget.sourceFps, m_enhanceTarget.displayFps);
    const int multiplier = interpolationMultiplier();
    if (multiplier > 0 && !interp::prepareRuntime()) {
        m_interpRung = int(m_interpLadder.size());
        m_interpNote = QStringLiteral("补帧启动失败");
    } else if (multiplier > 0) {
        const auto model = m_enhance == enhance::Preset::Anime ? interp::Model::Anime : interp::Model::General;
        const QByteArray rife = interp::filter(*m_interpBundle, model, multiplier, m_enhanceTarget.source);
        const QByteArray base = m_enhanceBase.value("vf");
        want.insert("vf", base.isEmpty() ? rife : base + ',' + rife); // after the user's own filters
    }
    if (interpolationMultiplier() > 0) {
        if (!m_interpTimer.isActive()) {
            m_governor.restart();
            m_clock.start();
            m_interpTimer.start(1000);
        }
    } else {
        m_interpTimer.stop();
    }
    for (auto it = want.cbegin(); it != want.cend(); ++it) {
        if (m_enhanceApplied.value(it.key()) == it.value())
            continue;
        if (mpv_set_property_string(h, it.key().constData(), it.value().constData()) < 0)
            qWarning("mpv: cannot set %s=%s", it.key().constData(), it.value().constData());
        m_enhanceApplied.insert(it.key(), it.value());
    }
    QString motion;
    if (!m_interpBundle)
        motion = QStringLiteral("此版本不含补帧");
    else if (const int m = interpolationMultiplier())
        motion = QStringLiteral("×%1 %2").arg(m).arg(interp::modelLabel(
            m_enhance == enhance::Preset::Anime ? interp::Model::Anime : interp::Model::General));
    else if (!m_interpNote.isEmpty())
        motion = m_interpNote + QStringLiteral(", 已关");
    const QString info = enhance::describe(m_enhance, m_level, m_enhanceTarget);
    const bool changed = info != m_enhanceInfo || motion != m_interpInfo;
    m_enhanceInfo = info;
    m_interpInfo = motion;
    return changed;
}

void MpvCore::setAudioFx(audiofx::Preset preset)
{
    if (preset == m_audioFx)
        return;
    m_audioFx = preset;
    applyAudioFx();
    updateAudioFxInfo();
    emit audioFxChanged();
}

// Setting `af` while playing rebuilds only the audio filter chain: playback goes on with a gap of a few ms
void MpvCore::applyAudioFx()
{
    if (!m_handle)
        return;
    mpv_handle *h = m_handle.get();
    if (!m_afBase) {
        char *v = mpv_get_property_string(h, "af");
        m_afBase = v ? QByteArray(v) : QByteArray();
        mpv_free(v);
        m_afApplied = *m_afBase;
    }
    const QByteArray want = audiofx::afValue(*m_afBase, m_audioFx, m_sofa);
    if (want == m_afApplied)
        return;
    // mpv keeps the old chain when the new one does not build: then the next switch tries again
    if (mpv_set_property_string(h, "af", want.constData()) < 0) {
        qWarning("mpv: cannot set af=%s", want.constData());
        return;
    }
    m_afApplied = want;
}

bool MpvCore::updateAudioFxInfo()
{
    const QString info = audiofx::describe(m_audioFx, m_audioChannels);
    if (info == m_audioFxInfo)
        return false;
    m_audioFxInfo = info;
    return true;
}

QImage MpvCore::screenshot(bool withSubtitles)
{
    if (!m_handle)
        return {};
    const char *args[] = {"screenshot-raw", withSubtitles ? "subtitles" : "video", nullptr};
    NodeGuard result;
    if (mpv_command_ret(m_handle.get(), args, &result.node) < 0)
        return {};
    return screenshotNodeToImage(&result.node);
}

} // namespace miru
