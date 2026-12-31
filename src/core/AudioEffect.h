// Audio presets (音效): each preset is an mpv `af` lavfi chain, applied live (mpv rebuilds only the audio filters)
#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace mitemite::audiofx {

enum class Preset { Off, Anime, Live, Surround };

// The label mpv knows the preset's filter by, so the user's own `af` (mpv.conf) stays in front of it
inline constexpr char kLabel[] = "@hxmitemite-fx";

std::optional<Preset> parse(const QString &name); // "off" | "anime" | "live" | "surround"
QString name(Preset preset);

// The lavfi graph of a preset; empty for Off. Every chain ends in the same limiter, so nothing clips
QString graph(Preset preset, const QString &sofaPath);

// The `af` value: the user's chain (base, as mpv printed it before the first preset) followed by the preset's
// labelled lavfi filter. The graph goes in mpv's %length% quoting, so commas, brackets and colons in it (and in
// the SOFA path) never reach mpv's own option parser
QByteArray afValue(const QByteArray &base, Preset preset, const QString &sofaPath);

// A value for a lavfi filter option (e.g. a file path) that survives both lavfi parsing levels:
// the filter's own option string, then the filtergraph
QString escapeOption(const QString &value);

// One short line for the menu: what the preset does to a source with this many channels (0: unknown)
QString describe(Preset preset, int channels);

// share/hx-mitemite/sofa/<file> beside the binary (installed, AppImage), else the source tree's copy (build tree)
QString bundledSofa();

} // namespace mitemite::audiofx
