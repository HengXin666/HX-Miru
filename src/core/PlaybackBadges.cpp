#include "PlaybackBadges.h"

#include <cmath>

namespace mitemite::badges {
namespace {

bool isHdrGamma(const QString &gamma)
{
    return gamma == u"pq" || gamma == u"hlg";
}

QString baseName(const QString &gamma)
{
    return gamma == u"pq" ? QStringLiteral("HDR10") : gamma == u"hlg" ? QStringLiteral("HLG") : QString();
}

// 杜比视界 / HDR10 / HLG; empty for SDR
QString rangeText(const Signal &s)
{
    if (s.dolbyVisionProfile >= 0) {
        // profile 5 has no compatible base layer; 7 and 8 carry HDR10 (8.4: HLG, 8.2: SDR) under the RPU
        const QString base = s.dolbyVisionProfile == 5 ? QString() : baseName(s.gamma);
        return base.isEmpty() ? QStringLiteral("杜比视界") : QStringLiteral("杜比视界 · ") + base;
    }
    return baseName(s.gamma);
}

QString resolutionText(QSize size)
{
    if (size.width() >= 7300 || size.height() >= 4100)
        return QStringLiteral("8K");
    // 3840x1600 scope crops are 4K too
    if (size.width() >= 3800 || size.height() >= 2100)
        return QStringLiteral("4K");
    return {};
}

// "60 帧" for what reaches the screen when that is a high frame rate: 补帧 counts, 59.94 reads as 60
QString frameRateText(const Signal &s)
{
    const double out = s.fps * (s.interpMultiplier > 0 ? s.interpMultiplier : 1);
    if (out < 47.5)
        return {};
    return QString::number(std::lround(out)) + QStringLiteral(" 帧");
}

QString audioText(const Signal &s)
{
    const QString layout = s.audioChannels == 8 ? QStringLiteral("7.1") : s.audioChannels == 6 ? QStringLiteral("5.1") : QString();
    if (s.surroundOn)
        return layout.isEmpty() ? QStringLiteral("环绕声") : layout + QStringLiteral(" 环绕声");
    return layout.isEmpty() ? QString() : layout + QStringLiteral(" 声道");
}

// Where the screen differs from what the source claims; empty when it shows the source as is
QString noteText(const Signal &s)
{
    QStringList parts;
    if (s.dolbyVisionProfile == 5)
        parts << QStringLiteral("P5 无兼容基础层, 色彩可能失真");
    else if (s.dolbyVisionProfile >= 0 && isHdrGamma(s.gamma))
        parts << QStringLiteral("按 ") + baseName(s.gamma) + QStringLiteral(" 基础层呈现");
    if (isHdrGamma(s.gamma) && !s.targetGamma.isEmpty() && !isHdrGamma(s.targetGamma))
        parts << QStringLiteral("已映射为 SDR 显示");
    return parts.join(QStringLiteral(" · "));
}

void appendIf(QStringList &list, const QString &text)
{
    if (!text.isEmpty())
        list << text;
}

} // namespace

Banner compute(const Signal &s)
{
    if (s.size.isEmpty() && s.dolbyVisionProfile < 0 && s.gamma.isEmpty())
        return {}; // nothing decoded yet

    const QString range = rangeText(s);
    const QString res = resolutionText(s.size);
    const QString fps = frameRateText(s);
    QStringList features;
    appendIf(features, s.interpMultiplier > 0 ? QStringLiteral("补帧已开启") : QString());
    appendIf(features, s.enhanceOn ? QStringLiteral("画质增强") : QString());
    appendIf(features, audioText(s));
    if (!isHdrGamma(s.gamma) && s.primaries == u"bt.2020")
        features << QStringLiteral("BT.2020 广色域");

    Banner b;
    b.note = noteText(s);
    if (!range.isEmpty()) {
        b.tier = s.dolbyVisionProfile >= 0 ? Tier::DolbyVision : Tier::Hdr;
        b.headline = range;
        appendIf(b.tags, res);
        appendIf(b.tags, fps);
        b.tags << features;
        return b;
    }
    const QString motion = QStringList{res, fps}.join(u' ').trimmed();
    if (!motion.isEmpty()) {
        b.tier = res.isEmpty() ? Tier::Motion : Tier::Uhd;
        b.headline = motion;
        // the user's own example: "4K 60 帧 · 补帧已开启"
        if (s.interpMultiplier > 0)
            b.headline += QStringLiteral(" · ") + features.takeFirst();
        b.tags = features;
        return b;
    }
    if (features.isEmpty())
        return {};
    b.tier = Tier::Feature;
    b.headline = features.mid(0, 2).join(QStringLiteral(" · "));
    b.tags = features.mid(2);
    return b;
}

QString tierName(Tier tier)
{
    switch (tier) {
    case Tier::DolbyVision: return QStringLiteral("dolby");
    case Tier::Hdr: return QStringLiteral("hdr");
    case Tier::Uhd: return QStringLiteral("uhd");
    case Tier::Motion: return QStringLiteral("motion");
    case Tier::Feature: return QStringLiteral("feature");
    case Tier::None: break;
    }
    return {};
}

QVariantMap Banner::toVariant() const
{
    if (isEmpty())
        return {};
    return {{QStringLiteral("tier"), tierName(tier)},
            {QStringLiteral("headline"), headline},
            {QStringLiteral("tags"), tags},
            {QStringLiteral("note"), note}};
}

} // namespace mitemite::badges
