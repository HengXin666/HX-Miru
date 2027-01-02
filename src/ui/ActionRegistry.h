// The one table of user actions: each AppAction registers here; the context menu, the command palette, the key
// settings and every Shortcut read it. Rebound keys persist in keys.ini beside the settings
#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QSettings>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace mitemite {

class ActionRegistry : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Actions)
    QML_SINGLETON
    // properties rather than calls, so a binding on them follows every registration and rebinding. Registrations
    // are told once the event loop runs again: the ~50 AppActions register while the window is created, and a
    // notification each made every binding on these (each Shortcut, 设置 → 快捷键's rows) run ~50 times (#81)
    // [{id, title, group, iconName, keys, defaults, customized, enabled, checkable, checked}], by group
    Q_PROPERTY(QVariantList entries READ list NOTIFY changed)
    // id -> the keys in force
    Q_PROPERTY(QVariantMap keymap READ keymap NOTIFY changed)
    // id -> the keys the user rebound it to (an empty list: unbound); what each AppAction's Shortcut binds to, over
    // its defaultKeys. Changes only when the user rebinds, never when an action registers
    Q_PROPERTY(QVariantMap overrides READ overrides NOTIFY overridesChanged)

public:
    // file: the ini that keeps the rebound keys; empty: nothing persists
    explicit ActionRegistry(const QString &file, QObject *parent = nullptr);

    // keys.ini next to the settings; the shooter (--screenshot-all) gets a scratch file
    static ActionRegistry *create(QQmlEngine *, QJSEngine *);

    // action: an object with actionId, title, group, defaultKeys and scopes; it leaves the table when destroyed
    Q_INVOKABLE void add(QObject *action);
    QVariantList list() const;
    QVariantMap keymap() const;
    QVariantMap overrides() const;
    // runs the action when it is enabled; false when it is unknown or disabled
    Q_INVOKABLE bool trigger(const QString &id);
    Q_INVOKABLE QObject *action(const QString &id) const;

    // the user's keys when rebound, else the defaults; PortableText, e.g. "Ctrl+Shift+P"
    Q_INVOKABLE QStringList keys(const QString &id) const;
    Q_INVOKABLE QStringList defaults(const QString &id) const;
    Q_INVOKABLE bool customized(const QString &id) const { return m_overrides.contains(id); }
    // an empty list unbinds the action; the defaults again drop the override
    Q_INVOKABLE void setKeys(const QString &id, const QStringList &keys);
    Q_INVOKABLE void reset(const QString &id);
    Q_INVOKABLE void resetAll();
    // the other actions that take key where their scopes meet id's ("global" meets every scope)
    Q_INVOKABLE QStringList conflicts(const QString &id, const QString &key) const;
    // the key, or "" for a lone modifier or a key that makes no sequence
    Q_INVOKABLE static QString sequenceFor(int key, int modifiers);
    Q_INVOKABLE static QString normalize(const QString &key);
    // how a key reads in the UI: "Ctrl+Shift+P", "Space", "Esc"
    Q_INVOKABLE static QString keyText(const QString &key);

signals:
    void changed();
    void overridesChanged();

private:
    struct Entry
    {
        QPointer<QObject> object;
        QString id;
        QStringList defaults;
        QStringList scopes;
    };
    const Entry *find(const QString &id) const;
    void save();
    void changedLater(); // one changed() for everything registered before the event loop runs again

    QList<Entry> m_entries;
    QHash<QString, QStringList> m_overrides;
    QString m_file;
    bool m_changedQueued = false;
};

} // namespace mitemite
