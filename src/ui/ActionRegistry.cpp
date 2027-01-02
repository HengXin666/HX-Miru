#include "ActionRegistry.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeySequence>
#include <QStandardPaths>

#include <algorithm>

namespace mitemite {
namespace {

const QString kGroup = QStringLiteral("keys");

// the order groups read in the menu, the palette and the settings; a group not listed follows, by name
const QStringList kGroupOrder = {QStringLiteral("播放"),  QStringLiteral("画面"), QStringLiteral("音轨与字幕"),
                                 QStringLiteral("看图"),  QStringLiteral("文件夹"), QStringLiteral("最近播放"),
                                 QStringLiteral("窗口"), QStringLiteral("通用")};

int groupRank(const QString &group)
{
    const qsizetype i = kGroupOrder.indexOf(group);
    return i < 0 ? int(kGroupOrder.size()) : int(i);
}

QStringList normalized(const QStringList &keys)
{
    QStringList out;
    for (const QString &k : keys) {
        const QString n = ActionRegistry::normalize(k);
        if (!n.isEmpty() && !out.contains(n))
            out.append(n);
    }
    return out;
}

bool scopesMeet(const QStringList &a, const QStringList &b)
{
    const QString global = QStringLiteral("global");
    if (a.isEmpty() || b.isEmpty() || a.contains(global) || b.contains(global))
        return true;
    return std::any_of(a.begin(), a.end(), [&](const QString &s) { return b.contains(s); });
}

} // namespace

ActionRegistry::ActionRegistry(const QString &file, QObject *parent) : QObject(parent), m_file(file)
{
    if (m_file.isEmpty())
        return;
    QSettings s(m_file, QSettings::IniFormat);
    s.beginGroup(kGroup);
    for (const QString &id : s.childKeys()) {
        const QJsonDocument doc = QJsonDocument::fromJson(s.value(id).toString().toUtf8());
        if (!doc.isArray())
            continue;
        QStringList keys;
        for (const QJsonValue &v : doc.array())
            keys.append(v.toString());
        m_overrides.insert(id, normalized(keys));
    }
}

ActionRegistry *ActionRegistry::create(QQmlEngine *, QJSEngine *)
{
    QString file;
    const QStringList args = QCoreApplication::arguments();
    if (args.contains(QStringLiteral("--self-test"))) {
        // rebinds keys to check them; nothing persists
    } else if (args.contains(QStringLiteral("--screenshot-all"))) {
        file = QDir::temp().filePath(QStringLiteral("hx-mitemite-shooter-keys.ini"));
        QFile::remove(file);
    } else {
        file = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + QStringLiteral("/keys.ini");
    }
    return new ActionRegistry(file);
}

void ActionRegistry::add(QObject *action)
{
    if (!action)
        return;
    const QString id = action->property("actionId").toString();
    if (id.isEmpty()) {
        qWarning("Actions: an action without actionId");
        return;
    }
    if (const Entry *e = find(id); e && e->object && e->object != action) {
        qWarning("Actions: %s is registered twice; the first one stays", qPrintable(id));
        return;
    }
    m_entries.removeIf([&](const Entry &e) { return e.id == id; });
    const Entry added{action, id, normalized(action->property("defaultKeys").toStringList()),
                      action->property("scopes").toStringList()};
    // two defaults on one key in one scope is a bug in the declarations: say so where it is made
    for (const Entry &e : m_entries)
        for (const QString &k : added.defaults)
            if (e.object && e.defaults.contains(k) && scopesMeet(e.scopes, added.scopes))
                qWarning("Actions: %s and %s both default to %s", qPrintable(e.id), qPrintable(id), qPrintable(k));
    m_entries.append(added);
    connect(action, &QObject::destroyed, this, [this, action] {
        m_entries.removeIf([&](const Entry &e) { return e.object == action || !e.object; });
        changedLater();
    });
    changedLater();
}

void ActionRegistry::changedLater()
{
    if (m_changedQueued)
        return;
    m_changedQueued = true;
    QMetaObject::invokeMethod(this, [this] {
        m_changedQueued = false;
        emit changed();
    }, Qt::QueuedConnection);
}

QVariantList ActionRegistry::list() const
{
    QList<const Entry *> sorted;
    for (const Entry &e : m_entries)
        if (e.object)
            sorted.append(&e);
    std::stable_sort(sorted.begin(), sorted.end(), [](const Entry *a, const Entry *b) {
        const QString ga = a->object->property("group").toString(), gb = b->object->property("group").toString();
        const int ra = groupRank(ga), rb = groupRank(gb);
        return ra != rb ? ra < rb : (ra == int(kGroupOrder.size()) && ga < gb);
    });
    QVariantList out;
    for (const Entry *e : sorted) {
        const QObject *o = e->object;
        out.append(QVariantMap{{QStringLiteral("id"), e->id},
                               {QStringLiteral("title"), o->property("title")},
                               {QStringLiteral("group"), o->property("group")},
                               {QStringLiteral("iconName"), o->property("iconName")},
                               {QStringLiteral("keys"), keys(e->id)},
                               {QStringLiteral("defaults"), e->defaults},
                               {QStringLiteral("customized"), customized(e->id)},
                               {QStringLiteral("enabled"), o->property("enabled")},
                               {QStringLiteral("checkable"), o->property("checkable")},
                               {QStringLiteral("checked"), o->property("checked")}});
    }
    return out;
}

QVariantMap ActionRegistry::keymap() const
{
    QVariantMap out;
    for (const Entry &e : m_entries)
        if (e.object)
            out.insert(e.id, keys(e.id));
    return out;
}

QVariantMap ActionRegistry::overrides() const
{
    QVariantMap out;
    for (auto it = m_overrides.cbegin(); it != m_overrides.cend(); ++it)
        out.insert(it.key(), it.value());
    return out;
}

bool ActionRegistry::trigger(const QString &id)
{
    const Entry *e = find(id);
    if (!e || !e->object || !e->object->property("enabled").toBool())
        return false;
    return QMetaObject::invokeMethod(e->object, "trigger");
}

QObject *ActionRegistry::action(const QString &id) const
{
    const Entry *e = find(id);
    return e ? e->object.data() : nullptr;
}

QStringList ActionRegistry::keys(const QString &id) const
{
    if (const auto it = m_overrides.constFind(id); it != m_overrides.cend())
        return *it;
    return defaults(id);
}

QStringList ActionRegistry::defaults(const QString &id) const
{
    const Entry *e = find(id);
    return e ? e->defaults : QStringList();
}

void ActionRegistry::setKeys(const QString &id, const QStringList &keys)
{
    const QStringList n = normalized(keys);
    if (n == defaults(id) && find(id))
        m_overrides.remove(id);
    else
        m_overrides.insert(id, n);
    save();
    emit overridesChanged();
    emit changed();
}

void ActionRegistry::reset(const QString &id)
{
    if (m_overrides.remove(id)) {
        save();
        emit overridesChanged();
        emit changed();
    }
}

void ActionRegistry::resetAll()
{
    if (m_overrides.isEmpty())
        return;
    m_overrides.clear();
    save();
    emit overridesChanged();
    emit changed();
}

QStringList ActionRegistry::conflicts(const QString &id, const QString &key) const
{
    const QString k = normalize(key);
    if (k.isEmpty())
        return {};
    const Entry *self = find(id);
    const QStringList scopes = self ? self->scopes : QStringList();
    QStringList out;
    for (const Entry &e : m_entries)
        if (e.object && e.id != id && scopesMeet(scopes, e.scopes) && keys(e.id).contains(k))
            out.append(e.id);
    return out;
}

QString ActionRegistry::sequenceFor(int key, int modifiers)
{
    switch (key) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
    case Qt::Key_unknown:
    case 0:
        return {};
    default:
        break;
    }
    Qt::KeyboardModifiers mods = Qt::KeyboardModifiers(modifiers) & ~Qt::KeypadModifier;
    // a symbol already carries its Shift ("+" is Shift+=); drop it so the key reads as the symbol, as the defaults do
    if (key > 0x20 && key < 0x7f && !(key >= Qt::Key_A && key <= Qt::Key_Z))
        mods &= ~Qt::ShiftModifier;
    return QKeySequence(QKeyCombination(mods, Qt::Key(key))).toString(QKeySequence::PortableText);
}

QString ActionRegistry::normalize(const QString &key)
{
    return QKeySequence::fromString(key, QKeySequence::PortableText).toString(QKeySequence::PortableText);
}

QString ActionRegistry::keyText(const QString &key)
{
    return QKeySequence::fromString(key, QKeySequence::PortableText).toString(QKeySequence::NativeText);
}

const ActionRegistry::Entry *ActionRegistry::find(const QString &id) const
{
    for (const Entry &e : m_entries)
        if (e.id == id)
            return &e;
    return nullptr;
}

void ActionRegistry::save()
{
    if (m_file.isEmpty())
        return;
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSettings s(m_file, QSettings::IniFormat);
    s.remove(kGroup);
    s.beginGroup(kGroup);
    for (auto it = m_overrides.cbegin(); it != m_overrides.cend(); ++it)
        s.setValue(it.key(), QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(it.value()))
                                                   .toJson(QJsonDocument::Compact)));
    s.endGroup();
    s.sync();
}

} // namespace mitemite
