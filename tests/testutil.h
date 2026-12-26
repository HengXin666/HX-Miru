// Small fixtures shared by the tests
#pragma once

#include <QColor>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QProcess>
#include <QStandardPaths>
#include <QString>

namespace testutil {

inline bool touch(const QString &path, const QByteArray &content = "x")
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(content);
    return true;
}

inline bool writeImage(const QString &path, int w, int h, const QColor &color = Qt::red)
{
    QImage img(w, h, QImage::Format_RGB32);
    img.fill(color);
    return img.save(path, "PNG");
}

// One second of 64x48 test video with ffmpeg; false when ffmpeg is missing or fails
inline bool makeVideo(const QString &path, double seconds = 1.0)
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
        return false;
    QProcess p;
    p.start(QStringLiteral("ffmpeg"), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"),
                                       QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                                       QStringLiteral("testsrc=size=64x48:rate=25:duration=%1").arg(seconds),
                                       QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), path});
    return p.waitForFinished(30000) && p.exitCode() == 0 && QFile::exists(path);
}

} // namespace testutil
