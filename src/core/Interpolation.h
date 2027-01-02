// 补帧 (motion interpolation): RIFE through mpv's vapoursynth filter, the multipliers to try on this screen, and
// the governor that steps down when the GPU cannot keep up
#pragma once

#include <QByteArray>
#include <QList>
#include <QSize>
#include <QString>

#include <optional>

namespace mitemite::interp {

// Off, twice the frame rate, or the largest whole multiple that fits the display's refresh rate
enum class Mode { Off, Double, Display };

std::optional<Mode> parse(const QString &name); // "off" | "x2" | "display"
QString name(Mode mode);

// More than this many frames per source frame is not worth the GPU even on a 240 Hz screen
inline constexpr int kMaxMultiplier = 8;

// rife-v4.6 for anime (light, the one real-time anime setups settled on), rife-v4.25-lite otherwise (upstream's
// current recommendation in its cheaper architecture)
enum class Model { Anime, General };
QString modelLabel(Model model);

// Source pixels a second each model turns into in-between frames, from bench/rife_bench.py on an RTX 4080 Laptop
// (driver 620.85) with a 4K 160 Hz and a 2560x1600 240 Hz screen and the usual apps on the GPU: 4.6 held 52-56
// MP/s from 720p to 1440p, 4.25 lite 32-40 (docs/rife-bench.md). Real time at m x needs fps * (m - 1) * pixels
double pixelRate(Model model);

// What the preset asks for, unless 4.25 lite cannot keep up with 2x at this size and 4.6 can: then 4.6
Model pick(Model preferred, QSize source, double sourceFps);

// The multipliers to try, best first; the governor walks down it and past its end interpolation is off.
// Display mode with an unknown frame rate or refresh rate starts at 2x. With the source size and frame rate known,
// rungs above 2x that pixelRate says cannot keep up are left out, and so is 2x itself (an empty ladder) when it
// needs more than kHeadroom times that rate: on the bench machine 1440p and 4K (9 frames a second at 2x)
inline constexpr double kHeadroom = 1.5;
QList<int> ladder(Mode mode, double sourceFps, double displayFps, QSize source = {}, Model model = Model::Anime);

// The bundled filter: the .vpy script, the RIFE plugin and its model directory
struct Bundle
{
    QString script;
    QString plugin;
    QString models;
};

// share/hx-mitemite/vs beside the binary when the loaded libmpv was built with VapourSynth; none in builds against a
// libmpv without it
std::optional<Bundle> bundled();

// The label of the RIFE entry in `vf`, so the player can tell from mpv's own vf that it is loaded
inline constexpr char kLabel[] = "@mitemite-rife";

// Frames the vapoursynth filter asks RIFE for at once
inline constexpr int kConcurrentFrames = 4;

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

// One governor sample asked of mpv without waiting: each reading goes out as an async get, the replies come back on
// the event path in any order, and the sample is whole once the last one is in
class Poll
{
public:
    enum Field { Drops, DecoderDrops, Avsync, Seeking, PausedForCache, VfFps, kFields };
    static const char *name(Field field); // the mpv property

    bool busy() const { return m_pending > 0; }
    void begin(double time); // a new round; false readings and zeros until their replies come
    void cancel();           // the round in flight (if any) gives no sample
    // a reply, no value when mpv could not read it; true when it completed a round that was not cancelled
    bool reply(int field, std::optional<double> value);
    // the sample of the last complete round; playing also needs what the player observes itself
    Sample sample(bool hasFile, bool paused, bool eof) const;
    double vfFps() const { return m_values[VfFps]; }

private:
    int m_pending = 0;
    bool m_stale = false;
    double m_time = 0;
    double m_values[kFields] = {};
};

} // namespace mitemite::interp
