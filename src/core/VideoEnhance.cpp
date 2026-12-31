#include "VideoEnhance.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#include <algorithm>

namespace mitemite::enhance {
namespace {

// A shader chain and its menu line. Anime4K's mode A (sharp sources) and B (soft, low-res sources) in their fast
// variants (M, then S for a second doubling), from its mpv instructions: measured on an RTX 4080 Laptop at 4K output
// they add about 3.5 ms a frame and no dropped frames, where the VL variants add about 10 ms and load the shared GPU
// enough to make the desktop stutter, so VL is the opt-in 高 level. The second x2 runs only when one doubling is not
// enough (AutoDownscalePre and the shaders' own WHEN lines decide by the output size). FSRCNNX (8 filters) doubles
// luma only when the picture is scaled up 1.3x or more
struct Chain
{
    const char *label;
    QList<const char *> shaders;
};

const Chain kAnimeSharp{"Anime4K A",
                        {"Anime4K_Clamp_Highlights.glsl", "Anime4K_Restore_CNN_M.glsl", "Anime4K_Upscale_CNN_x2_M.glsl",
                         "Anime4K_AutoDownscalePre_x2.glsl", "Anime4K_AutoDownscalePre_x4.glsl",
                         "Anime4K_Upscale_CNN_x2_S.glsl"}};
const Chain kAnimeSoft{"Anime4K B",
                       {"Anime4K_Clamp_Highlights.glsl", "Anime4K_Restore_CNN_Soft_M.glsl",
                        "Anime4K_Upscale_CNN_x2_M.glsl", "Anime4K_AutoDownscalePre_x2.glsl",
                        "Anime4K_AutoDownscalePre_x4.glsl", "Anime4K_Upscale_CNN_x2_S.glsl"}};
// 高: the VL restore and first doubling from Anime4K's high-end GPU instructions, M for a second doubling
const Chain kAnimeSharpHigh{"Anime4K A 高",
                            {"Anime4K_Clamp_Highlights.glsl", "Anime4K_Restore_CNN_VL.glsl",
                             "Anime4K_Upscale_CNN_x2_VL.glsl", "Anime4K_AutoDownscalePre_x2.glsl",
                             "Anime4K_AutoDownscalePre_x4.glsl", "Anime4K_Upscale_CNN_x2_M.glsl"}};
const Chain kAnimeSoftHigh{"Anime4K B 高",
                           {"Anime4K_Clamp_Highlights.glsl", "Anime4K_Restore_CNN_Soft_VL.glsl",
                            "Anime4K_Upscale_CNN_x2_VL.glsl", "Anime4K_AutoDownscalePre_x2.glsl",
                            "Anime4K_AutoDownscalePre_x4.glsl", "Anime4K_Upscale_CNN_x2_M.glsl"}};
const Chain kLive{"FSRCNNX", {"FSRCNNX_x2_8-0-4-1.glsl"}};

constexpr int kSoftBelow = 900;     // sources under 900 lines take Anime4K's mode B
constexpr double kNativeBelow = 1.2; // scaled up less than this, there is nothing to reconstruct

// How much the picture grows to fill the screen; 0 while the size is unknown
double fitScale(const Target &t)
{
    if (t.source.isEmpty() || t.screen.isEmpty())
        return 0;
    return std::min(double(t.screen.width()) / t.source.width(), double(t.screen.height()) / t.source.height());
}

const Chain *chainFor(Preset p, Level l, const Target &t)
{
    if (p == Preset::Off || fitScale(t) < kNativeBelow)
        return nullptr;
    if (p == Preset::Live)
        return &kLive;
    const bool soft = t.source.height() < kSoftBelow;
    if (l == Level::High)
        return soft ? &kAnimeSoftHigh : &kAnimeSharpHigh;
    return soft ? &kAnimeSoft : &kAnimeSharp;
}

} // namespace

std::optional<Preset> parse(const QString &name)
{
    if (name == u"off")
        return Preset::Off;
    if (name == u"anime")
        return Preset::Anime;
    if (name == u"live")
        return Preset::Live;
    return std::nullopt;
}

QString name(Preset preset)
{
    switch (preset) {
    case Preset::Anime: return QStringLiteral("anime");
    case Preset::Live: return QStringLiteral("live");
    case Preset::Off: break;
    }
    return QStringLiteral("off");
}

std::optional<Level> parseLevel(const QString &name)
{
    if (name == u"standard")
        return Level::Standard;
    if (name == u"high")
        return Level::High;
    return std::nullopt;
}

QString name(Level level)
{
    return level == Level::High ? QStringLiteral("high") : QStringLiteral("standard");
}

Options options(Preset preset, Level level, const Target &target)
{
    Options out;
    if (preset == Preset::Off)
        return out;
    if (const Chain *c = chainFor(preset, level, target)) {
        QStringList paths;
        for (const char *s : c->shaders)
            paths << QDir(target.shaderDir).filePath(QString::fromLatin1(s));
        out.emplace_back("glsl-shaders", paths.join(u':').toUtf8());
    }
    if (preset == Preset::Live)
        out.emplace_back("deband", "yes");
    return out;
}

QString describe(Preset preset, Level level, const Target &target)
{
    if (preset == Preset::Off)
        return QStringLiteral("原画");
    if (target.source.isEmpty())
        return {};
    const Chain *c = chainFor(preset, level, target);
    return c ? QString::fromLatin1(c->label) : QStringLiteral("片源已够清晰, 不放大");
}

QString bundledShaderDir()
{
    const QString installed = QCoreApplication::applicationDirPath() + QStringLiteral("/../share/hx-mitemite/shaders");
    if (QFileInfo(installed).isDir())
        return QDir::cleanPath(installed);
    return QStringLiteral(MITEMITE_SOURCE_SHADER_DIR);
}

} // namespace mitemite::enhance
