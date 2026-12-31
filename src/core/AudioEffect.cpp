#include "AudioEffect.h"

#include <QCoreApplication>
#include <QFileInfo>

namespace mitemite::audiofx {
namespace {

// Filters and options are the ones FFmpeg 6.1 has (the libavfilter in the AppImage, from Ubuntu 24.04); they work
// on any channel layout, so a 5.1 track keeps its channels until mpv downmixes for the device.
//
// Every chain ends in a sample-peak limiter at -2 dBFS (0.79) with its own latency compensated and auto-level off.
// It limits each channel, and mpv may still downmix 5.1 to stereo after it, which adds channels together: the
// 1 dB of headroom keeps the true peak at or under -1 dBTP on the test programmes, 5.1 included
// (docs/audio-presets.md has the numbers)
const char kLimiter[] = "alimiter=limit=0.79:attack=5:release=60:level=0:latency=1";

// 番剧: +2.5 dB presence around 3 kHz for dialogue; a gentle soft-knee 2:1 compressor above -24 dBFS with slow
// release and +6 dB makeup; then a slow normaliser (0.4 s frames smoothed over 21 of them, about 8 s) toward
// -20 dBFS RMS with at most +9.5 dB. Quiet dialogue scenes come up about 8 dB, a loud OP comes down about 3 dB,
// and an explosion keeps its punch because the gain moves over seconds, not beats
const char kAnime[] = "equalizer=f=3000:t=q:w=0.9:g=2.5,"
                      "acompressor=threshold=0.063:ratio=2:attack=20:release=400:knee=6:makeup=2,"
                      "dynaudnorm=f=400:g=21:p=0.95:r=0.1:m=3";

// 真人: rumble cut, a little less boom at 250 Hz, +3.5 dB presence at 3.2 kHz, a soft-knee 2.5:1 compressor
// (threshold -20 dBFS) for voices, then a faster normaliser (0.25 s frames over 15, about 4 s, up to +18 dB):
// a quiet speaker and a loud one end up close
const char kLive[] = "highpass=f=70,equalizer=f=250:t=q:w=1:g=-1.5,equalizer=f=3200:t=q:w=0.8:g=3.5,"
                     "acompressor=threshold=0.1:ratio=2.5:attack=15:release=250:knee=4:makeup=1.6,"
                     "dynaudnorm=f=250:g=15:p=0.95:r=0.1:m=8";

// 环绕: the track is laid out as 7.1 first (a stereo or 5.1 track keeps its channels in place, the rest silent), then
// every channel is rendered to two ears through the bundled HRIRs at its standard speaker angle; frequency-domain
// convolution, LFE 3 dB down. sofalizer takes 3 dB off per input channel, so a fixed 7.1 input lets one gain
// (+21 dB = 8 x 3 - 3) land every layout at the loudness of a plain stereo playback
const char kSurroundHead[] = "aformat=channel_layouts=7.1,sofalizer=sofa=";
const char kSurroundTail[] = ":type=freq:normalize=1:lfegain=-3:gain=21";

} // namespace

std::optional<Preset> parse(const QString &name)
{
    if (name == u"off")
        return Preset::Off;
    if (name == u"anime")
        return Preset::Anime;
    if (name == u"live")
        return Preset::Live;
    if (name == u"surround")
        return Preset::Surround;
    return std::nullopt;
}

QString name(Preset preset)
{
    switch (preset) {
    case Preset::Anime: return QStringLiteral("anime");
    case Preset::Live: return QStringLiteral("live");
    case Preset::Surround: return QStringLiteral("surround");
    case Preset::Off: break;
    }
    return QStringLiteral("off");
}

QString escapeOption(const QString &value)
{
    // Level 1, the filter's option string: quote it, an embedded quote closes, is escaped, and reopens
    QString quoted = u'\'' + QString(value).replace(u'\'', QStringLiteral("'\\''")) + u'\'';
    // Level 2, the filtergraph: escape what it splits on, the quotes and backslashes of level 1 included
    QString out;
    out.reserve(quoted.size() * 2);
    for (const QChar c : quoted) {
        if (c == u'\\' || c == u'\'' || c == u'[' || c == u']' || c == u',' || c == u';')
            out += u'\\';
        out += c;
    }
    return out;
}

QString graph(Preset preset, const QString &sofaPath)
{
    QString chain;
    switch (preset) {
    case Preset::Off: return {};
    case Preset::Anime: chain = QString::fromLatin1(kAnime); break;
    case Preset::Live: chain = QString::fromLatin1(kLive); break;
    case Preset::Surround:
        chain = QString::fromLatin1(kSurroundHead) + escapeOption(sofaPath) + QString::fromLatin1(kSurroundTail);
        break;
    }
    return chain + u',' + QString::fromLatin1(kLimiter);
}

QByteArray afValue(const QByteArray &base, Preset preset, const QString &sofaPath)
{
    const QByteArray g = graph(preset, sofaPath).toUtf8();
    if (g.isEmpty())
        return base;
    QByteArray ours = QByteArray(kLabel) + ":lavfi=graph=%" + QByteArray::number(g.size()) + '%' + g;
    return base.isEmpty() ? ours : base + ',' + ours;
}

QString describe(Preset preset, int channels)
{
    switch (preset) {
    case Preset::Off: return QStringLiteral("原声");
    case Preset::Anime: return QStringLiteral("对白更清楚, 响度缓慢拉平");
    case Preset::Live: return QStringLiteral("人声增强, 响度拉平");
    case Preset::Surround:
        if (channels > 2)
            return QStringLiteral("%1 声道 → 耳机虚拟环绕").arg(channels == 6 ? QStringLiteral("5.1")
                                                              : channels == 8 ? QStringLiteral("7.1")
                                                                              : QString::number(channels));
        if (channels > 0)
            return QStringLiteral("立体声片源, 耳机前方声像");
        return QStringLiteral("耳机虚拟环绕");
    }
    return {};
}

QString bundledSofa()
{
    static const QString file = QStringLiteral("sadie2-d1-horizontal.sofa");
    const QString installed = QCoreApplication::applicationDirPath() + QStringLiteral("/../share/hx-mitemite/sofa/") + file;
    if (QFileInfo::exists(installed))
        return QFileInfo(installed).canonicalFilePath();
    return QStringLiteral(MITEMITE_SOURCE_SOFA_DIR "/") + file;
}

} // namespace mitemite::audiofx
