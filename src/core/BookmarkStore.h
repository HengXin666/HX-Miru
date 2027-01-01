// 书签: time points per video file with an optional note, in <state>/bookmarks.json keyed by absolute path, kept the
// way progress.json is (StateFile: versioned, a broken file moved aside, a newer build's file read-only). Every
// change re-reads the file first, so two windows adding bookmarks never drop each other's.
#pragma once

#include "update/state_file.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>

namespace mitemite {

struct Bookmark
{
    double time = 0;
    QString note;
    QDateTime created;
};

class BookmarkStore
{
public:
    // a new bookmark this close to one already there is the same bookmark
    static constexpr double kSameSeconds = 1.0;

    // Empty stateDir: mitemiteStateDir()
    explicit BookmarkStore(const QString &stateDir = {});

    QString filePath() const { return m_state.path(); }
    bool readOnly() const { return m_readOnly; }
    // sorted by time
    QList<Bookmark> list(const QString &path);
    // false when one is already within kSameSeconds, or the file is read-only
    bool add(const QString &path, double time, const QString &note = {});
    // the bookmark at time (as list() gave it); false when there is none
    bool remove(const QString &path, double time);
    bool setNote(const QString &path, double time, const QString &note);

private:
    void reload();
    bool save();

    hxui::update::StateFile m_state;
    QHash<QString, QList<Bookmark>> m_items;
    bool m_readOnly = false;
};

// The player's bookmarks of one file for QML: list is [{time, note}] sorted by time
class Bookmarks : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)
    Q_PROPERTY(bool readOnly READ readOnly NOTIFY listChanged)

public:
    explicit Bookmarks(QObject *parent = nullptr, const QString &stateDir = {});

    QString path() const { return m_path; }
    void setPath(const QString &path);
    QVariantList list() const { return m_list; }
    bool readOnly() const { return m_store.readOnly(); }

    Q_INVOKABLE bool add(double time, const QString &note = {});
    Q_INVOKABLE bool remove(double time);
    Q_INVOKABLE bool setNote(double time, const QString &note);
    // re-read, for a change another window made
    Q_INVOKABLE void refresh();

signals:
    void pathChanged();
    void listChanged();

private:
    QString m_path;
    QVariantList m_list;
    BookmarkStore m_store;
};

} // namespace mitemite
