// 真人高档: 2xLiveActionV1_SPAN on TensorRT through vs-mlrt's plugin in mpv's vapoursynth filter. What is installed,
// the engine for a source size, building one in the background, and the vf entry that runs it
#pragma once

#include <QByteArray>
#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QSize>
#include <QString>

#include <memory>
#include <optional>

namespace mitemite::livesr {

// script: the bundled vs/span.vpy. dataDir holds what is downloaded (plugin, TensorRT, the model), cacheDir the
// engines built from it: $XDG_DATA_HOME/hx-mitemite/trt and $XDG_CACHE_HOME/hx-mitemite/trt. gpuInfo is the NVIDIA
// driver's /proc directory, one subdirectory per GPU with an information file
struct Paths
{
    QString script;
    QString dataDir;
    QString cacheDir;
    QString gpuInfo;
};
Paths defaultPaths();

// An installed runtime: fixed names under dataDir, all present
struct Runtime
{
    QString plugin;  // libvstrt.so
    QString nvinfer; // lib/libnvinfer.so.11, loaded into the player first so the plugin resolves it
    QString model;   // 2xLiveActionV1_SPAN_fp16.onnx
    QString builder; // hx-trt-build <onnx> <engine> <width> <height>, prints "progress <0-100>" lines
    QString version; // TensorRT's version, the first line of VERSION
};
std::optional<Runtime> installed(const QString &dataDir);

// The loaded libmpv was built with VapourSynth (the AppImage's is; Ubuntu's is not)
bool vapoursynthLinked();

// The first NVIDIA GPU's model, empty without the proprietary driver
QString gpuName(const QString &gpuInfo);

// A TensorRT engine only runs on the GPU model and TensorRT version it was built with, at the input size it was built
// for (static shapes are the fastest)
QString engineFile(const QString &cacheDir, const QString &gpu, const QString &trtVersion, QSize input);

// Source pixels a second SPAN turns out on an RTX 4080 Laptop (driver 620.85, TensorRT 11.5 fp16): the engine alone
// took 23.5 ms for a 720p frame and 48.4 ms for 1080p (#88), about 40 MP/s; this leaves room for the conversions
inline constexpr double kPixelRate = 37e6;
// SPAN is only for sources up to 720 lines (its 2x then stays within 1440p, the screens it is for)
inline constexpr int kMaxLines = 720;
bool smallEnough(QSize source);
// fps: frames a second reaching SPAN, the 补帧 multiplier included
bool keepsUp(QSize source, double fps);

// The label of the SPAN entry in `vf`, after the RIFE one when 补帧 runs too
inline constexpr char kLabel[] = "@mitemite-span";
QByteArray filter(const QString &script, const Runtime &runtime, const QString &engine);

// What the tier does for one source: a vf entry, or why the standard chain stays
struct Pick
{
    QByteArray vf;
    QString note;
};

class Tier : public QObject
{
    Q_OBJECT
public:
    explicit Tier(Paths paths = defaultPaths(), QObject *parent = nullptr);
    ~Tier() override;

    // Never blocks: a missing engine starts its build, TensorRT loads on a worker thread, and changed() says when
    // to ask again
    Pick pick(QSize source, double fps);
    // mpv could not run the entry for this size: the standard chain for it until the player restarts
    void failed(QSize source);

signals:
    void changed();

private:
    void build(QSize source, const QString &engine);
    void built(int exitCode, QProcess::ExitStatus status);

    Paths m_paths;
    std::optional<Runtime> m_runtime;
    QString m_gpu;
    enum class Load { Idle, Loading, Ready, Failed } m_load = Load::Idle;
    QFutureWatcher<bool> m_loader;
    std::unique_ptr<QProcess> m_builder;
    QSize m_building;
    QString m_buildTarget;
    int m_progress = 0;
    QHash<QString, QString> m_failed; // "WxH" -> why it does not run
};

} // namespace mitemite::livesr
