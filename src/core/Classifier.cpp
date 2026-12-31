#include "Classifier.h"

#include "DirScan.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace mitemite {
namespace {

QString journalPath(const QString &dir)
{
    return QDir(dir).filePath(QString::fromLatin1(Classifier::kJournalName));
}

QString legacyJournalPath(const QString &dir)
{
    return QDir(dir).filePath(QString::fromLatin1(Classifier::kLegacyJournalName));
}

// The journal undo reads: the current one, else one left by HX-Miru
QString readableJournalPath(const QString &dir)
{
    const QString current = journalPath(dir);
    return QFileInfo::exists(current) || !QFileInfo::exists(legacyJournalPath(dir)) ? current
                                                                                   : legacyJournalPath(dir);
}

bool writeJournal(const QString &dir, const QList<MoveOp> &ops, const QStringList &createdDirs)
{
    QJsonArray moves;
    const QDir base(dir);
    for (const MoveOp &op : ops)
        moves.append(QJsonObject{{QStringLiteral("from"), base.relativeFilePath(op.from)},
                                 {QStringLiteral("to"), base.relativeFilePath(op.to)}});
    const QJsonObject root{{QStringLiteral("version"), 1},
                           {QStringLiteral("created"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                           {QStringLiteral("createdDirs"), QJsonArray::fromStringList(createdDirs)},
                           {QStringLiteral("moves"), moves}};
    QSaveFile file(journalPath(dir));
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}

} // namespace

Classifier::Classifier(QObject *parent)
    : QObject(parent), m_imageFolder(QStringLiteral("图片")), m_videoFolder(QStringLiteral("视频"))
{
}

void Classifier::setImageFolder(const QString &name)
{
    if (name.isEmpty() || name == m_imageFolder || name.contains(u'/'))
        return;
    m_imageFolder = name;
    emit foldersChanged();
}

void Classifier::setVideoFolder(const QString &name)
{
    if (name.isEmpty() || name == m_videoFolder || name.contains(u'/'))
        return;
    m_videoFolder = name;
    emit foldersChanged();
}

QString Classifier::freeName(const QString &dir, const QString &fileName, const QStringList &taken)
{
    const QDir d(dir);
    const QFileInfo fi(fileName);
    const QString base = fi.completeBaseName();
    const QString suffix = fi.suffix().isEmpty() ? QString() : u'.' + fi.suffix();
    QString candidate = fileName;
    for (int n = 1; QFileInfo::exists(d.filePath(candidate)) || taken.contains(candidate); ++n)
        candidate = base + u'-' + QString::number(n) + suffix;
    return candidate;
}

QList<MoveOp> Classifier::plan(const QString &dir) const
{
    QList<MoveOp> ops;
    const QDir base(dir);
    QHash<QString, QStringList> taken; // names already handed out per target folder
    ScanOptions options;
    options.includeHidden = false;
    for (const DirEntry &e : scanDirectory(base.absolutePath(), options)) {
        const QString folder = e.kind == MediaKind::Image ? m_imageFolder : m_videoFolder;
        const QString target = base.filePath(folder);
        const QString name = freeName(target, e.name, taken.value(folder));
        taken[folder].append(name);
        ops.push_back({e.path, QDir(target).filePath(name)});
    }
    return ops;
}

int Classifier::apply(const QString &dir, const QList<MoveOp> &ops, QString *error)
{
    QStringList createdDirs;
    for (const QString &folder : {m_imageFolder, m_videoFolder}) {
        const QString path = QDir(dir).filePath(folder);
        if (!QFileInfo::exists(path)) {
            if (!QDir().mkpath(path)) {
                if (error)
                    *error = QStringLiteral("cannot create ") + path;
                return 0;
            }
            createdDirs << folder;
        }
    }
    // The journal is written first so an interrupted run can still be undone
    if (!writeJournal(dir, ops, createdDirs)) {
        if (error)
            *error = QStringLiteral("cannot write ") + journalPath(dir);
        return 0;
    }
    QList<MoveOp> done;
    for (const MoveOp &op : ops) {
        // rename() replaces on POSIX, so check again right before moving
        if (QFileInfo::exists(op.to) || !QFile::rename(op.from, op.to)) {
            if (error && error->isEmpty())
                *error = QStringLiteral("cannot move ") + op.from;
            continue;
        }
        done.push_back(op);
    }
    writeJournal(dir, done, createdDirs);
    return int(done.size());
}

int Classifier::undo(const QString &dir, QString *error)
{
    const QString journal = readableJournalPath(dir);
    QFile file(journal);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("nothing to undo");
        return 0;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    const QDir base(dir);
    int restored = 0;
    const QJsonArray moves = root.value(QStringLiteral("moves")).toArray();
    for (auto it = moves.end(); it != moves.begin();) {
        const QJsonObject m = (--it)->toObject();
        const QString from = base.filePath(m.value(QStringLiteral("from")).toString());
        const QString to = base.filePath(m.value(QStringLiteral("to")).toString());
        if (QFileInfo::exists(to) && !QFileInfo::exists(from) && QFile::rename(to, from))
            ++restored;
        else if (error && error->isEmpty())
            *error = QStringLiteral("could not restore ") + from;
    }
    // Folders the apply created go away again when empty; rmdir refuses non-empty ones
    for (const QJsonValue &v : root.value(QStringLiteral("createdDirs")).toArray())
        base.rmdir(v.toString());
    QFile::remove(journal);
    return restored;
}

QVariantList Classifier::planFor(const QString &dir) const
{
    QVariantList out;
    for (const MoveOp &op : plan(dir)) {
        const QString folder = QFileInfo(QFileInfo(op.to).absolutePath()).fileName();
        out.append(QVariantMap{
            {QStringLiteral("from"), op.from},
            {QStringLiteral("to"), op.to},
            {QStringLiteral("name"), QFileInfo(op.from).fileName()},
            {QStringLiteral("kind"), folder == m_imageFolder ? QStringLiteral("image") : QStringLiteral("video")}});
    }
    return out;
}

int Classifier::applyPlan(const QString &dir)
{
    QString error;
    const int moved = apply(dir, plan(dir), &error);
    if (!error.isEmpty())
        emit failed(error);
    emit applied(dir, moved);
    return moved;
}

int Classifier::undoLast(const QString &dir)
{
    QString error;
    const int restored = undo(dir, &error);
    if (!error.isEmpty())
        emit failed(error);
    emit undone(dir, restored);
    return restored;
}

bool Classifier::canUndo(const QString &dir) const
{
    return QFileInfo::exists(readableJournalPath(dir));
}

} // namespace mitemite
