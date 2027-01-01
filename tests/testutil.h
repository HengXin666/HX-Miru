// Small fixtures shared by the tests
#pragma once

#include <QColor>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QList>
#include <QProcess>
#include <QStandardPaths>
#include <QString>

#include <utility>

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

// A short test video carrying chapters ({start seconds, title}, each running to the next, the last to the end) in
// an mkv, with ffmpeg through an FFMETADATA file; false when ffmpeg is missing or fails
inline bool makeChapteredVideo(const QString &path, double seconds, const QList<std::pair<double, QString>> &chapters)
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
        return false;
    QString meta = QStringLiteral(";FFMETADATA1\n");
    for (qsizetype i = 0; i < chapters.size(); ++i) {
        const double end = i + 1 < chapters.size() ? chapters[i + 1].first : seconds;
        meta += QStringLiteral("[CHAPTER]\nTIMEBASE=1/1000\nSTART=%1\nEND=%2\ntitle=%3\n")
                    .arg(qRound64(chapters[i].first * 1000)).arg(qRound64(end * 1000)).arg(chapters[i].second);
    }
    const QString metaPath = path + QStringLiteral(".ffmeta");
    if (!touch(metaPath, meta.toUtf8()))
        return false;
    QProcess p;
    p.start(QStringLiteral("ffmpeg"),
            {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
             QStringLiteral("lavfi"), QStringLiteral("-i"),
             QStringLiteral("testsrc=size=64x48:rate=10:duration=%1").arg(seconds), QStringLiteral("-i"), metaPath,
             QStringLiteral("-map_metadata"), QStringLiteral("1"), QStringLiteral("-map_chapters"), QStringLiteral("1"),
             QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), path});
    const bool ok = p.waitForFinished(30000) && p.exitCode() == 0 && QFile::exists(path);
    QFile::remove(metaPath);
    return ok;
}

} // namespace testutil
