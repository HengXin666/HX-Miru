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
// enough (AutoDownscalePre and the shaders' own WHEN lines decide by the output size). Live: ArtCNN_C4F16_DS doubles
// luma and lowers 8x8 block edges, KrigBilateral brings chroma up to it by the luma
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
const Chain kLive{"ArtCNN + KrigBilateral", {"ArtCNN_C4F16_DS.glsl", "KrigBilateral.glsl"}};

constexpr int kSoftBelow = 900; // sources under 900 lines take Anime4K's mode B

// Live runs at any upscale (its deblocking pays off below 1.2x too); at 1:1 the double would only be scaled back down
bool scaledUp(Preset p, const Target &t)
{
    const double s = upscale(t);
    return p == Preset::Live ? s > 1 : s >= kNativeBelow;
}

const Chain *chainFor(Preset p, Level l, const Target &t)
{
    if (p == Preset::Off || !scaledUp(p, t))
        return nullptr;
    if (p == Preset::Live)
        return &kLive;
    const bool soft = t.source.height() < kSoftBelow;
    if (l == Level::High)
        return soft ? &kAnimeSoftHigh : &kAnimeSharpHigh;
    return soft ? &kAnimeSoft : &kAnimeSharp;
}

QString sizeText(QSize s) { return QStringLiteral("%1×%2").arg(s.width()).arg(s.height()); }

} // namespace

double upscale(const Target &t)
{
    if (t.source.isEmpty())
        return 0;
    const QSize shown = t.quarterTurn ? t.source.transposed() : t.source;
    double fit = 0;
    if (!t.screen.isEmpty())
        fit = std::min(double(t.screen.width()) / shown.width(), double(t.screen.height()) / shown.height());
    return std::max(fit, t.viewScale);
}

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
    if (const Chain *c = chainFor(preset, level, target))
        return QString::fromLatin1(c->label) + (target.cropped ? QStringLiteral(" · 只算可见区域") : QString());
    // the reason it is off, with the sizes behind it: a 1080p film on a 1080p screen is never scaled up until zoomed
    QString why = preset == Preset::Live
                      ? QStringLiteral("没有放大 (片源 %1").arg(sizeText(target.source))
                      : QStringLiteral("放大不到 %1 倍 (片源 %2").arg(kNativeBelow).arg(sizeText(target.source));
    if (!target.screen.isEmpty())
        why += QStringLiteral(", 全屏 ") + sizeText(target.screen);
    return why + QStringLiteral("), 放大画面 (Ctrl+=) 后生效");
}

QByteArray hookOf(Preset preset)
{
    return preset == Preset::Live ? QByteArrayLiteral("LUMA") : QByteArrayLiteral("MAIN");
}

Shader cropShader(QRect c)
{
    // the output is the crop at 1:1. mpv takes a smaller hooked texture for the whole frame scaled down, so it keeps
    // no offset: the player's zoom and pan are compensated instead (crop::compensate). HOOKED_pos runs 0..1 across
    // the output
    const QByteArray text = QStringLiteral(R"(//!DESC HX-MiteMite visible crop
//!HOOK NATIVE
//!BIND HOOKED
//!WIDTH %3
//!HEIGHT %4
vec4 hook()
{
    return HOOKED_tex((HOOKED_pos * vec2(%3.0, %4.0) + vec2(%1.0, %2.0)) * HOOKED_pt);
}
)")
                                .arg(c.x())
                                .arg(c.y())
                                .arg(c.width())
                                .arg(c.height())
                                .toUtf8();
    return {QStringLiteral("crop-%1-%2-%3x%4.glsl").arg(c.x()).arg(c.y()).arg(c.width()).arg(c.height()), text};
}

Shader saveOriginal(Preset preset)
{
    const QByteArray hook = hookOf(preset);
    const QByteArray text = "//!DESC HX-MiteMite original for comparison\n//!HOOK " + hook +
                            "\n//!BIND HOOKED\n//!SAVE MITEMITE_ORIG\nvec4 hook()\n{\n    return HOOKED_tex(HOOKED_pos);\n}\n";
    return {QStringLiteral("orig-%1.glsl").arg(QString::fromLatin1(hook).toLower()), text};
}

namespace {

// "OUTPUT.w NATIVE.w / 2.0 <": one axis of the stock scale test, as Anime4K's AutoDownscalePre writes it
struct AxisTest
{
    bool height = false;
    double threshold = 0;
    bool below = false; // "<" (else ">")
};

// The stock AutoDownscalePre condition: tests of OUTPUT over NATIVE on both axes, joined by "*". Empty when the
// line is anything else
std::optional<QList<AxisTest>> axisTests(const QList<QByteArray> &t)
{
    QList<AxisTest> tests;
    int joins = 0;
    for (qsizetype i = 0; i < t.size();) {
        if (t[i] == "*") {
            ++joins;
            ++i;
            continue;
        }
        if (i + 5 > t.size())
            return std::nullopt;
        const bool w = t[i] == "OUTPUT.w" && t[i + 1] == "NATIVE.w";
        const bool h = t[i] == "OUTPUT.h" && t[i + 1] == "NATIVE.h";
        bool number = false;
        const double threshold = t[i + 3].toDouble(&number);
        if ((!w && !h) || t[i + 2] != "/" || !number || (t[i + 4] != "<" && t[i + 4] != ">"))
            return std::nullopt;
        tests.append({h, threshold, t[i + 4] == "<"});
        i += 5;
    }
    if (tests.isEmpty() || joins != tests.size() - 1)
        return std::nullopt;
    return tests;
}

QByteArray number(double v) { return QByteArray::number(v, 'g', 6); }

} // namespace

QByteArray followView(const QByteArray &glsl, double pixelAspect)
{
    // NATIVE_CROPPED is mpv's source rectangle in the units of the texture being hooked: the visible part of MAIN
    // (or LUMA) wherever the chain stands. The visible part in NATIVE's units is NATIVE_CROPPED * NATIVE / MAIN,
    // and the size that brings it to the screen is MAIN * OUTPUT / NATIVE_CROPPED
    static const QList<std::pair<QByteArray, QByteArray>> when = {
        {"MAIN.w", "NATIVE_CROPPED.w"},
        {"MAIN.h", "NATIVE_CROPPED.h"},
        {"LUMA.w", "NATIVE_CROPPED.w"},
        {"LUMA.h", "NATIVE_CROPPED.h"},
    };
    static const QList<std::pair<QByteArray, QByteArray>> size = {
        {"OUTPUT.w", "MAIN.w OUTPUT.w * NATIVE_CROPPED.w /"},
        {"OUTPUT.h", "MAIN.h OUTPUT.h * NATIVE_CROPPED.h /"},
    };
    if (!(pixelAspect > 0))
        pixelAspect = 1;
    QList<QByteArray> lines = glsl.split('\n');
    for (QByteArray &line : lines) {
        const bool isWhen = line.startsWith("//!WHEN ");
        const bool isSize = line.startsWith("//!WIDTH ") || line.startsWith("//!HEIGHT ");
        // a WHEN without OUTPUT compares planes (KrigBilateral's CHROMA.w LUMA.w <), not the view
        if ((!isWhen && !isSize) || (isWhen && !line.contains("OUTPUT")))
            continue;
        const bool cr = line.endsWith('\r'); // the Anime4K files have CRLF line ends
        const int head = line.indexOf(' ') + 1;
        QList<QByteArray> tokens = line.mid(head, line.size() - head - (cr ? 1 : 0)).split(' ');
        tokens.removeAll(QByteArray());
        if (const auto tests = isWhen ? axisTests(tokens) : std::nullopt) {
            // The scale on each axis written out is 7 tokens: four tests come to 39, over mpv's limit of 32
            // (MAX_SZEXP_SIZE, "Error while parsing WHEN!" and the shader is dropped). The picture keeps its
            // aspect, so the height's scale is the width's over the pixel aspect: every test becomes a bound on
            // the width's scale, and the tightest bound each way is all that is left
            const QByteArray scale = "OUTPUT.w MAIN.w * NATIVE_CROPPED.w NATIVE.w * /";
            std::optional<double> below, above;
            for (const AxisTest &a : *tests) {
                const double bound = a.height ? a.threshold * pixelAspect : a.threshold;
                if (a.below)
                    below = below ? std::min(*below, bound) : bound;
                else
                    above = above ? std::max(*above, bound) : bound;
            }
            QList<QByteArray> out;
            if (below)
                out << scale << number(*below) << "<";
            if (above)
                out << scale << number(*above) << ">";
            if (below && above)
                out << "*";
            line = line.left(head) + out.join(' ') + (cr ? "\r" : "");
            continue;
        }
        for (QByteArray &t : tokens)
            for (const auto &[from, to] : isWhen ? when : size)
                if (t == from)
                    t = to;
        line = line.left(head) + tokens.join(' ') + (cr ? "\r" : "");
    }
    return lines.join('\n');
}

int expressionSize(const QByteArray &line)
{
    const int head = line.indexOf(' ');
    if (head < 0)
        return 0;
    int n = 0;
    for (const QByteArray &t : line.mid(head + 1).trimmed().split(' '))
        n += !t.isEmpty();
    return n;
}

double quantizeSplit(double split)
{
    return std::round(std::clamp(split, 0.0, 1.0) * 512) / 512;
}

Shader mixShader(Preset preset, double split, bool originalLeft)
{
    const QByteArray hook = hookOf(preset);
    const QString at = QString::number(quantizeSplit(split), 'f', 6);
    const QString text = QStringLiteral(R"(//!DESC HX-MiteMite comparison
//!HOOK %1
//!BIND HOOKED
//!BIND MITEMITE_ORIG
// Catmull-Rom in 9 bilinear taps (the original is smaller than the enhanced plane when the chain doubled it)
vec4 original(vec2 pos)
{
    vec2 size = MITEMITE_ORIG_size;
    vec2 p = pos * size;
    vec2 t1 = floor(p - 0.5) + 0.5;
    vec2 f = p - t1;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 p0 = (t1 - 1.0) / size;
    vec2 p3 = (t1 + 2.0) / size;
    vec2 p12 = (t1 + w2 / w12) / size;
    vec4 c = vec4(0.0);
    c += MITEMITE_ORIG_tex(vec2(p0.x, p0.y)) * w0.x * w0.y;
    c += MITEMITE_ORIG_tex(vec2(p12.x, p0.y)) * w12.x * w0.y;
    c += MITEMITE_ORIG_tex(vec2(p3.x, p0.y)) * w3.x * w0.y;
    c += MITEMITE_ORIG_tex(vec2(p0.x, p12.y)) * w0.x * w12.y;
    c += MITEMITE_ORIG_tex(vec2(p12.x, p12.y)) * w12.x * w12.y;
    c += MITEMITE_ORIG_tex(vec2(p3.x, p12.y)) * w3.x * w12.y;
    c += MITEMITE_ORIG_tex(vec2(p0.x, p3.y)) * w0.x * w3.y;
    c += MITEMITE_ORIG_tex(vec2(p12.x, p3.y)) * w12.x * w3.y;
    c += MITEMITE_ORIG_tex(vec2(p3.x, p3.y)) * w3.x * w3.y;
    return c;
}
vec4 hook()
{
    bool left = HOOKED_pos.x < %2;
    return left == %3 ? original(HOOKED_pos) : HOOKED_tex(HOOKED_pos);
}
)")
                             .arg(QString::fromLatin1(hook), at, originalLeft ? QStringLiteral("true") : QStringLiteral("false"));
    return {QStringLiteral("mix-%1-%2-%3.glsl")
                .arg(QString::fromLatin1(hook).toLower(), at, originalLeft ? QStringLiteral("l") : QStringLiteral("r")),
            text.toUtf8()};
}

QString bundledShaderDir()
{
    const QString installed = QCoreApplication::applicationDirPath() + QStringLiteral("/../share/hx-mitemite/shaders");
    if (QFileInfo(installed).isDir())
        return QDir::cleanPath(installed);
    return QStringLiteral(MITEMITE_SOURCE_SHADER_DIR);
}

} // namespace mitemite::enhance
