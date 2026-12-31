// Picture enhancement presets (画质增强): each preset is the mpv options it sets for a source on a screen
#pragma once

#include <QByteArray>
#include <QList>
#include <QSize>
#include <QString>

#include <optional>
#include <utility>

namespace mitemite::enhance {

enum class Preset { Off, Anime, Live };
// 高 swaps Anime4K's fast CNNs for the VL ones (about 3x the GPU time); FSRCNNX has a single level
enum class Level { Standard, High };

using Options = QList<std::pair<QByteArray, QByteArray>>;

struct Target
{
    QSize source;      // decoded video size (dwidth x dheight); empty before the first frame
    QSize screen;      // the window's screen in device pixels: the largest the picture gets (fullscreen)
    QString shaderDir; // the bundled shaders
    double sourceFps = 0;  // container frame rate; 0 while unknown
    double displayFps = 0; // the screen's refresh rate; 0 while unknown
};

// Every option a preset may set. Off puts back what they were before the first preset (mpv.conf included)
inline constexpr const char *kManaged[] = {"glsl-shaders", "deband", "vf"};

std::optional<Preset> parse(const QString &name); // "off" | "anime" | "live"
QString name(Preset preset);
std::optional<Level> parseLevel(const QString &name); // "standard" | "high"
QString name(Level level);

// What the preset sets for this target; options it leaves alone are absent
Options options(Preset preset, Level level, const Target &target);

// One short line for the menu: what the preset is doing on this target
QString describe(Preset preset, Level level, const Target &target);

// share/hx-mitemite/shaders beside the binary (installed, AppImage), else the source tree's copy (build tree)
QString bundledShaderDir();

} // namespace mitemite::enhance
