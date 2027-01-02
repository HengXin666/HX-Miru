#include "LiveSr.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>

#include <dlfcn.h>

#include <algorithm>

namespace mitemite::livesr {
namespace {

QString sizeKey(QSize s)
{
    return QStringLiteral("%1x%2").arg(s.width()).arg(s.height());
}

QString firstLine(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readLine()).trimmed();
}

// mpv's %length% quoting keeps ':' ',' and '=' inside a sub-option value
QByteArray quoted(const QByteArray &v)
{
    return '%' + QByteArray::number(v.size()) + '%' + v;
}

} // namespace

Paths defaultPaths()
{
    const QString root = QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/.."));
    return {root + QStringLiteral("/share/hx-mitemite/vs/span.vpy"),
            QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/hx-mitemite/trt"),
            QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/hx-mitemite/trt"),
            QStringLiteral("/proc/driver/nvidia/gpus")};
}

std::optional<Runtime> installed(const QString &dataDir)
{
    const QDir d(dataDir);
    Runtime r{d.filePath(QStringLiteral("libvstrt.so")), d.filePath(QStringLiteral("lib/libnvinfer.so.11")),
              d.filePath(QStringLiteral("2xLiveActionV1_SPAN_fp16.onnx")), d.filePath(QStringLiteral("hx-trt-build")),
              firstLine(d.filePath(QStringLiteral("VERSION")))};
    if (r.version.isEmpty())
        return std::nullopt;
    for (const QString &f : {r.plugin, r.nvinfer, r.model, r.builder})
        if (!QFileInfo::exists(f))
            return std::nullopt;
    return r;
}

bool vapoursynthLinked()
{
    return dlsym(RTLD_DEFAULT, "getVSScriptAPI") != nullptr;
}

QString gpuName(const QString &gpuInfo)
{
    const QStringList gpus = QDir(gpuInfo).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &g : gpus) {
        QFile f(gpuInfo + u'/' + g + QStringLiteral("/information"));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        for (const QByteArray &line : f.readAll().split('\n'))
            if (line.startsWith("Model:"))
                return QString::fromUtf8(line.mid(6)).trimmed();
    }
    return {};
}

QString engineFile(const QString &cacheDir, const QString &gpu, const QString &trtVersion, QSize input)
{
    static const QRegularExpression unsafe(QStringLiteral("[^A-Za-z0-9.]+"));
    QString g = gpu;
    g.replace(unsafe, QStringLiteral("-"));
    return QDir(cacheDir).filePath(QStringLiteral("span_%1_trt%2_%3.engine").arg(g, trtVersion, sizeKey(input)));
}

bool smallEnough(QSize source)
{
    return !source.isEmpty() && std::min(source.width(), source.height()) <= kMaxLines;
}

bool keepsUp(QSize source, double fps)
{
    return !source.isEmpty() && fps > 0 && fps * double(source.width()) * source.height() <= kPixelRate;
}

QByteArray filter(const QString &script, const Runtime &runtime, const QString &engine)
{
    const QJsonObject params{{QStringLiteral("plugin"), runtime.plugin}, {QStringLiteral("engine"), engine}};
    return QByteArray(kLabel) + ":vapoursynth=file=" + quoted(script.toUtf8()) +
           ":buffered-frames=4:concurrent-frames=2:user-data=" +
           quoted(QJsonDocument(params).toJson(QJsonDocument::Compact));
}

Tier::Tier(Paths paths, QObject *parent)
    : QObject(parent), m_paths(std::move(paths)), m_runtime(installed(m_paths.dataDir)), m_gpu(gpuName(m_paths.gpuInfo))
{
    connect(&m_loader, &QFutureWatcher<bool>::finished, this, [this] {
        m_load = m_loader.result() ? Load::Ready : Load::Failed;
        emit changed();
    });
}

Tier::~Tier()
{
    if (m_builder) {
        m_builder->disconnect(this);
        m_builder->kill();
        m_builder->waitForFinished(2000);
        QFile::remove(m_buildTarget + QStringLiteral(".part"));
    }
    m_loader.waitForFinished();
}

Pick Tier::pick(QSize source, double fps)
{
    if (!m_runtime)
        return {{}, QStringLiteral("高档运行库未安装")};
    if (m_gpu.isEmpty())
        return {{}, QStringLiteral("高档要 NVIDIA 显卡驱动")};
    if (source.isEmpty())
        return {};
    if (!smallEnough(source))
        return {{}, QStringLiteral("只用于 720p 及以下片源")};
    if (!keepsUp(source, fps))
        return {{}, QStringLiteral("显卡跟不上 %1 × %2 fps").arg(sizeKey(source)).arg(fps, 0, 'f', 0)};
    if (const auto it = m_failed.constFind(sizeKey(source)); it != m_failed.cend())
        return {{}, *it};
    const QString engine = engineFile(m_paths.cacheDir, m_gpu, m_runtime->version, source);
    if (!QFileInfo::exists(engine)) {
        if (!m_builder)
            build(source, engine);
        if (m_building == source)
            return {{}, QStringLiteral("首次使用, 正在为 %1 构建 TensorRT 引擎 %2%").arg(sizeKey(source)).arg(m_progress)};
        return {{}, QStringLiteral("正在构建另一个尺寸的 TensorRT 引擎")};
    }
    // mpv loads the plugin, and the plugin resolves libnvinfer by its soname: the one in dataDir, loaded here first
    switch (m_load) {
    case Load::Idle: {
        m_load = Load::Loading;
        const QByteArray lib = QFile::encodeName(m_runtime->nvinfer);
        m_loader.setFuture(QtConcurrent::run([lib] { return dlopen(lib.constData(), RTLD_NOW | RTLD_GLOBAL) != nullptr; }));
        return {{}, QStringLiteral("正在加载 TensorRT")};
    }
    case Load::Loading: return {{}, QStringLiteral("正在加载 TensorRT")};
    case Load::Failed: return {{}, QStringLiteral("TensorRT 加载失败")};
    case Load::Ready: break;
    }
    return {filter(m_paths.script, *m_runtime, engine), {}};
}

void Tier::failed(QSize source)
{
    m_failed.insert(sizeKey(source), QStringLiteral("高档启动失败"));
}

void Tier::build(QSize source, const QString &engine)
{
    QDir().mkpath(QFileInfo(engine).absolutePath());
    m_building = source;
    m_buildTarget = engine;
    m_progress = 0;
    m_builder = std::make_unique<QProcess>();
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LD_LIBRARY_PATH"), QFileInfo(m_runtime->nvinfer).absolutePath());
    m_builder->setProcessEnvironment(env);
    m_builder->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_builder.get(), &QProcess::readyReadStandardOutput, this, [this] {
        int progress = m_progress;
        while (m_builder->canReadLine()) {
            const QByteArray line = m_builder->readLine().trimmed();
            if (line.startsWith("progress "))
                progress = std::clamp(line.mid(9).toInt(), 0, 100);
        }
        if (progress != m_progress) {
            m_progress = progress;
            emit changed();
        }
    });
    connect(m_builder.get(), &QProcess::finished, this, &Tier::built);
    connect(m_builder.get(), &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            built(-1, QProcess::CrashExit);
    });
    // written beside the engine and renamed when whole, so a killed build never leaves an engine that fails to load
    m_builder->start(m_runtime->builder, {m_runtime->model, engine + QStringLiteral(".part"),
                                          QString::number(source.width()), QString::number(source.height())});
}

void Tier::built(int exitCode, QProcess::ExitStatus status)
{
    if (!m_builder)
        return;
    const QString part = m_buildTarget + QStringLiteral(".part");
    const bool ok = status == QProcess::NormalExit && exitCode == 0 && QFileInfo(part).size() > 0 &&
                    QFile::rename(part, m_buildTarget);
    if (!ok) {
        QFile::remove(part);
        qWarning("livesr: the TensorRT engine for %s was not built (exit %d)", qPrintable(sizeKey(m_building)), exitCode);
        m_failed.insert(sizeKey(m_building), QStringLiteral("TensorRT 引擎构建失败"));
    }
    m_builder.release()->deleteLater();
    m_building = {};
    emit changed();
}

} // namespace mitemite::livesr
