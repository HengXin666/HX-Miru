// Splits a mixed directory into image and video subfolders, with a dry-run plan and an undo journal
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>

namespace mitemite {

struct MoveOp
{
    QString from; // absolute
    QString to;   // absolute, never an existing file
};

class Classifier : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString imageFolder READ imageFolder WRITE setImageFolder NOTIFY foldersChanged)
    Q_PROPERTY(QString videoFolder READ videoFolder WRITE setVideoFolder NOTIFY foldersChanged)

public:
    static constexpr const char *kJournalName = ".hx-mitemite-undo.json";
    // Written by the app under its earlier name HX-Miru; still undone, never written
    static constexpr const char *kLegacyJournalName = ".hx-miru-undo.json";

    explicit Classifier(QObject *parent = nullptr);

    QString imageFolder() const { return m_imageFolder; }
    void setImageFolder(const QString &name);
    QString videoFolder() const { return m_videoFolder; }
    void setVideoFolder(const QString &name);

    // Top-level images and videos of dir, hidden files skipped, each with a free target name
    QList<MoveOp> plan(const QString &dir) const;
    // Performs the moves and writes the journal; returns how many moved
    int apply(const QString &dir, const QList<MoveOp> &ops, QString *error = nullptr);
    // Moves back what the journal lists and is still where it was put; returns how many returned
    int undo(const QString &dir, QString *error = nullptr);

    // QML: [{from, to, name, kind}] for the dry-run list
    Q_INVOKABLE QVariantList planFor(const QString &dir) const;
    Q_INVOKABLE int applyPlan(const QString &dir);
    Q_INVOKABLE int undoLast(const QString &dir);
    Q_INVOKABLE bool canUndo(const QString &dir) const;

    // name.ext, name-1.ext, name-2.ext ... first one not present on disk nor in taken
    static QString freeName(const QString &dir, const QString &fileName, const QStringList &taken = {});

signals:
    void foldersChanged();
    void applied(const QString &dir, int moved);
    void undone(const QString &dir, int restored);
    void failed(const QString &message);

private:
    QString m_imageFolder;
    QString m_videoFolder;
};

} // namespace mitemite
