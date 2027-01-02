// Picture enhancement presets (画质增强): each preset is the mpv options it sets for a source on a screen
#pragma once

#include <QByteArray>
#include <QList>
#include <QRect>
#include <QSize>
#include <QString>

#include <optional>
#include <utility>

namespace mitemite::enhance {

enum class Preset { Off, Anime, Live };
// 高 swaps Anime4K's fast CNNs for the VL ones (about 3x the GPU time); the live chain has a single level
enum class Level { Standard, High };

using Options = QList<std::pair<QByteArray, QByteArray>>;

struct Target
{
    QSize source;      // decoded video size (dwidth x dheight); empty before the first frame
    QSize screen;      // the window's screen in device pixels: the largest the picture gets (fullscreen)
    QString shaderDir; // the bundled shaders
    double sourceFps = 0;  // container frame rate; 0 while unknown
    double displayFps = 0; // the screen's refresh rate; 0 while unknown
    double viewScale = 0;  // screen pixels per video pixel as shown now, the player's zoom included; 0 while unknown
    bool cropped = false;  // the shaders run on the visible part of a zoomed picture only
    bool quarterTurn = false; // rotated by 90 or 270 degrees: shown with the source's sides swapped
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

// How far the picture is scaled up at most: fullscreen on this screen, or the zoomed view when that is larger
double upscale(const Target &target);
// Below this Anime4K sets nothing: scaled up less, there is nothing to reconstruct. Live runs at any upscale over 1
inline constexpr double kNativeBelow = 1.2;

// Shaders the player writes per view around a preset's chain. mpv caches a shader file by its path, so the name
// carries everything in the text
struct Shader
{
    QString fileName;
    QByteArray text;
};
// The plane the comparison splits: Anime4K hooks MAIN (RGB), live ArtCNN LUMA (before planes are merged; its
// KrigBilateral chroma runs on both halves)
QByteArray hookOf(Preset preset);
// Keeps the decoded frame's rectangle crop (storage pixels, the frame's aspect) at NATIVE, before the chain: every
// pass after works on it alone, and mpv takes it for the whole frame (zoom and pan go through crop::compensate).
// Anime4K only (the live chain runs on the luma and chroma planes, before NATIVE)
Shader cropShader(QRect crop);
// Saves the hooked plane before the chain as MITEMITE_ORIG, for the comparison
Shader saveOriginal(Preset preset);
// After the chain: the saved plane left of split (a fraction across the plane) and the enhanced one right of it,
// or the other way round; split 1 with originalLeft shows only the original. Catmull-Rom for the original, so its
// half is not softer than mpv's own scaler would make it
Shader mixShader(Preset preset, double split, bool originalLeft);
// A bundled shader rewritten to size itself by what the view shows: its WHEN and WIDTH/HEIGHT lines measure the
// visible part (mpv's NATIVE_CROPPED) instead of the whole plane. Unzoomed the two are the same; zoomed, the
// stock lines see the whole frame against a window-sized OUTPUT, so Anime4K's AutoDownscalePre squeezes its x2
// result back to the window before mpv blows the visible part up again with its plain scaler. pixelAspect is the
// video's (display over storage aspect, 1 for square pixels): AutoDownscalePre's two-axis test only fits mpv's
// 32-term limit as a test on the width's scale, with the height's bounds moved over by it. A WHEN line without
// OUTPUT compares planes and is kept
QByteArray followView(const QByteArray &glsl, double pixelAspect = 1);
// Terms in a //!WHEN, //!WIDTH or //!HEIGHT line's expression; mpv 0.40 takes at most kMaxExpression
int expressionSize(const QByteArray &line);
inline constexpr int kMaxExpression = 32;
// split as written into the shader: steps of 1/512, so a drag reuses compiled programs
double quantizeSplit(double split);

// share/hx-mitemite/shaders beside the binary (installed, AppImage), else the source tree's copy (build tree)
QString bundledShaderDir();

} // namespace mitemite::enhance
