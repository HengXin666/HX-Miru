// 补帧 (motion interpolation): RIFE through mpv's vapoursynth filter, the multipliers to try on this screen, and
// the governor that steps down when the GPU cannot keep up
#pragma once

#include <QByteArray>
#include <QList>
#include <QSize>
#include <QString>

#include <optional>

namespace miru::interp {

// Off, twice the frame rate, or the largest whole multiple that fits the display's refresh rate
enum class Mode { Off, Double, Display };

std::optional<Mode> parse(const QString &name); // "off" | "x2" | "display"
QString name(Mode mode);

// More than this many frames per source frame is not worth the GPU even on a 240 Hz screen
inline constexpr int kMaxMultiplier = 8;

// The multipliers to try, best first; the governor walks down it and past its end interpolation is off.
// Display mode with an unknown frame rate or refresh rate starts at 2x
QList<int> ladder(Mode mode, double sourceFps, double displayFps);

// rife-v4.6 for anime (light, the one real-time anime setups settled on), rife-v4.25-lite otherwise (upstream's
// current recommendation in its cheaper architecture)
enum class Model { Anime, General };
QString modelLabel(Model model);

// The bundled filter: the .vpy script, the RIFE plugin and its model directory
struct Bundle
{
    QString script;
    QString plugin;
    QString models;
};

// share/hx-miru/vs beside the binary when the loaded libmpv was built with VapourSynth; none in builds against a
// libmpv without it
std::optional<Bundle> bundled();

// The vf entry for one rung: a labelled vapoursynth filter with its parameters in user-data
QByteArray filter(const Bundle &bundle, Model model, int multiplier, QSize source);

// Starts the bundled Python before VapourSynth does, so it uses the stdlib in the AppImage and not whatever the
// host has, without exporting PYTHONHOME to the processes the player starts. True when Python is ready (already
// running, started here, or not bundled so VapourSynth starts the host's)
bool prepareRuntime();

struct Sample
{
    double time = 0;    // seconds, monotonic
    qint64 drops = 0;   // frames mpv dropped so far (output + decoder)
    double avsync = 0;  // audio minus video, seconds
    bool playing = false; // not paused, seeking or waiting for the cache
};

// Watches one rung: after a warm-up, a window counts as bad when frames are dropped at more than a tenth of the
// output rate or audio and video drift apart; two bad windows in a row mean step down
class Governor
{
public:
    static constexpr double kWarmup = 3.0;
    static constexpr double kWindow = 2.0;
    static constexpr double kDropShare = 0.1;
    static constexpr double kMaxAvsync = 0.2;
    static constexpr int kBadWindows = 2;

    void restart() { m_started = false; }
    // outputFps is the frame rate the rung produces; true when it cannot keep up
    bool overloaded(const Sample &s, double outputFps);

private:
    bool m_started = false;
    bool m_wasPlaying = false;
    double m_since = 0;      // warm-up start
    double m_windowStart = 0;
    qint64 m_windowDrops = 0;
    int m_bad = 0;
};

} // namespace miru::interp
