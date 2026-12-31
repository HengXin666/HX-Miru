// 画质横幅: what the player shows the viewer when a file opens with something worth announcing (杜比视界, HDR,
// 4K, high frame rate, 补帧, 画质增强, 环绕声). A pure mapping from what mpv reports to the banner's words
#pragma once

#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace mitemite::badges {

// What mpv says about the playing file, and what the player is doing to it right now
struct Signal
{
    QSize size;                  // video-params w x h
    double fps = 0;              // container-fps, 0 when unknown
    QString gamma;               // video-params/gamma: "pq", "hlg", "bt.1886", ...
    QString primaries;           // video-params/primaries: "bt.2020", "bt.709", ...
    int dolbyVisionProfile = -1; // selected video track's dolby-vision-profile, -1 when none
    QString targetGamma;         // video-target-params/gamma: what the renderer outputs, empty when unknown
    int interpMultiplier = 0;    // 补帧 running now (x2 ...), 0 when off or fallen back
    bool enhanceOn = false;      // 画质增强 shaders applied
    bool surroundOn = false;     // 音效 "环绕" preset running
    int audioChannels = 0;       // source channel count, 0 when unknown

    bool operator==(const Signal &) const = default;
};

// Look of the banner, strongest claim first
enum class Tier { None, DolbyVision, Hdr, Uhd, Motion, Feature };

struct Banner
{
    Tier tier = Tier::None;
    QString headline;  // the big line: "杜比视界 · HDR10", "4K 60 帧 · 补帧已开启"
    QStringList tags;  // the rest, each a short chip: "4K", "60 帧", "画质增强", "5.1 环绕声"
    QString note;      // what the screen really gets, when it differs from the source ("已映射为 SDR 显示")

    bool isEmpty() const { return tier == Tier::None; }
    // for QML: {tier, headline, tags, note}; empty map when there is nothing to announce
    QVariantMap toVariant() const;
};

Banner compute(const Signal &s);

QString tierName(Tier tier); // "dolby" | "hdr" | "uhd" | "motion" | "feature" | ""

} // namespace mitemite::badges
