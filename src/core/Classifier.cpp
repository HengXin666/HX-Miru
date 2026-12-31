#include "Classifier.h"

#include "DirScan.h"

#include "update/state_file.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>

namespace mitemite {
namespace {

using hxui::update::StateFile;

constexpr int kJournalSchema = 1;

StateFile journalFile(const QString &path)
{
    return StateFile(path, kJournalSchema,
                     {QStringLiteral("created"), QStringLiteral("createdDirs"), QStringLiteral("moves")},
                     QStringLiteral("version"));
}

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

// A journal of a newer build is kept and not replaced; a broken one is moved aside first
bool writeJournal(const QString &dir, const QList<MoveOp> &ops, const QStringList &createdDirs, QString *error)
{
    StateFile file = journalFile(journalPath(dir));
    if (file.load().status == StateFile::Status::Newer) {
        if (error)
            *error = QStringLiteral("%1 was written by a newer HX-MiteMite; undo it there first").arg(file.path());
        return false;
    }
    QJsonArray moves;
    const QDir base(dir);
    for (const MoveOp &op : ops)
        moves.append(QJsonObject{{QStringLiteral("from"), base.relativeFilePath(op.from)},
                                 {QStringLiteral("to"), base.relativeFilePath(op.to)}});
    const QJsonObject root{{QStringLiteral("created"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                           {QStringLiteral("createdDirs"), QJsonArray::fromStringList(createdDirs)},
                           {QStringLiteral("moves"), moves}};
    if (file.save(root))
        return true;
    if (error)
        *error = file.error();
    return false;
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
    if (!writeJournal(dir, ops, createdDirs, error))
        return 0;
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
    writeJournal(dir, done, createdDirs, nullptr);
    return int(done.size());
}

int Classifier::undo(const QString &dir, QString *error)
{
    const QString journal = readableJournalPath(dir);
    StateFile file = journalFile(journal);
    const StateFile::Loaded loaded = file.load();
    // only a journal this build understands is acted on and removed; a broken one stays as .corrupt-<time>
    QString refused;
    switch (loaded.status) {
    case StateFile::Status::Missing:
        refused = QStringLiteral("nothing to undo");
        break;
    case StateFile::Status::Corrupt:
        refused = QStringLiteral("%1 is unreadable (%2); kept as %3").arg(journal, loaded.error, loaded.backupPath);
        break;
    case StateFile::Status::Newer:
        refused = QStringLiteral("%1 was written by a newer HX-MiteMite; undo it there").arg(journal);
        break;
    case StateFile::Status::Ok:
    case StateFile::Status::Older:
        break;
    }
    if (!refused.isEmpty()) {
        if (error)
            *error = refused;
        return 0;
    }
    const QJsonObject &root = loaded.data;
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
