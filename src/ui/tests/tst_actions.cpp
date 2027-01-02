// Actions: defaults, rebinding that survives a restart, conflicts by scope, reset, key capture
#include "ActionRegistry.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using mitemite::ActionRegistry;

// stands in for AppAction: the properties Actions reads, and trigger()
class FakeAction : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString actionId MEMBER actionId CONSTANT)
    Q_PROPERTY(QString title MEMBER title CONSTANT)
    Q_PROPERTY(QString group MEMBER group CONSTANT)
    Q_PROPERTY(QStringList defaultKeys MEMBER defaultKeys CONSTANT)
    Q_PROPERTY(QStringList scopes MEMBER scopes CONSTANT)
    Q_PROPERTY(bool enabled MEMBER enabled)

public:
    FakeAction(QString id, QString g, QStringList keys, QStringList sc)
        : actionId(std::move(id)), title(actionId), group(std::move(g)), defaultKeys(std::move(keys)), scopes(std::move(sc))
    {
    }
    Q_INVOKABLE void trigger() { ++runs; }

    QString actionId, title, group;
    QStringList defaultKeys, scopes;
    bool enabled = true;
    int runs = 0;
};

class TstActions : public QObject
{
    Q_OBJECT
    QTemporaryDir m_tmp;
    QString file() const { return m_tmp.filePath(QStringLiteral("keys.ini")); }

    // the player's and the viewer's actions in the shapes the app registers them
    static std::vector<std::unique_ptr<FakeAction>> sample()
    {
        std::vector<std::unique_ptr<FakeAction>> v;
        v.push_back(std::make_unique<FakeAction>("player.playPause", "播放", QStringList{"Space"}, QStringList{"player"}));
        v.push_back(std::make_unique<FakeAction>("player.mute", "播放", QStringList{"M"}, QStringList{"player"}));
        v.push_back(std::make_unique<FakeAction>("viewer.next", "看图", QStringList{"Right", "Space"}, QStringList{"viewer"}));
        v.push_back(std::make_unique<FakeAction>("window.fullscreen", "窗口", QStringList{"F", "F11"}, QStringList{"global"}));
        return v;
    }

private slots:
    void init() { QFile::remove(file()); }

    void defaultsAndOrder()
    {
        ActionRegistry r(file());
        auto acts = sample();
        for (auto &a : acts)
            r.add(a.get());
        QCOMPARE(r.keys("window.fullscreen"), (QStringList{"F", "F11"}));
        QCOMPARE(r.keymap().value("window.fullscreen").toStringList(), (QStringList{"F", "F11"}));
        QVERIFY(!r.customized("player.mute"));
        const QVariantList l = r.list();
        QCOMPARE(l.size(), 4);
        // 播放 before 看图 before 窗口, whatever the registration order
        QCOMPARE(l.first().toMap().value("id").toString(), QStringLiteral("player.playPause"));
        QCOMPARE(l.last().toMap().value("id").toString(), QStringLiteral("window.fullscreen"));
    }

    // The window registers ~50 actions while it is built: the bindings on entries and keymap hear of them once,
    // after the event loop runs again, and registering rebinds nothing, so no Shortcut re-reads its keys (#81)
    void registrationsNotifyOnce()
    {
        ActionRegistry r(file());
        QSignalSpy changed(&r, &ActionRegistry::changed);
        QSignalSpy rebound(&r, &ActionRegistry::overridesChanged);
        auto acts = sample();
        for (auto &a : acts)
            r.add(a.get());
        QCOMPARE(r.list().size(), 4); // the table itself is current at once
        QCOMPARE(changed.count(), 0);
        QTRY_COMPARE(changed.count(), 1);
        QCoreApplication::processEvents();
        QCOMPARE(changed.count(), 1);
        QCOMPARE(rebound.count(), 0);
        QVERIFY(r.overrides().isEmpty());

        r.setKeys("player.mute", {"k"});
        QCOMPARE(rebound.count(), 1);
        QCOMPARE(changed.count(), 2); // rebinding is told at once
        QCOMPARE(r.overrides().value("player.mute").toStringList(), QStringList{"K"});
        r.setKeys("window.fullscreen", {});
        QVERIFY(r.overrides().contains("window.fullscreen")); // unbound on purpose stays an empty override
        r.reset("player.mute");
        QCOMPARE(rebound.count(), 3);
        QVERIFY(!r.overrides().contains("player.mute"));
    }

    void rebindSurvivesRestart()
    {
        {
            ActionRegistry r(file());
            auto acts = sample();
            for (auto &a : acts)
                r.add(a.get());
            QSignalSpy spy(&r, &ActionRegistry::changed);
            r.setKeys("player.mute", {"ctrl+m"});
            QCOMPARE(spy.count(), 1);
            r.setKeys("window.fullscreen", {}); // unbound on purpose
            QCOMPARE(r.keys("player.mute"), QStringList{"Ctrl+M"});
            QCOMPARE(r.keymap().value("player.mute").toStringList(), QStringList{"Ctrl+M"});
        }
        ActionRegistry r(file());
        auto acts = sample();
        for (auto &a : acts)
            r.add(a.get());
        QCOMPARE(r.keys("player.mute"), QStringList{"Ctrl+M"});
        QVERIFY(r.customized("window.fullscreen"));
        QVERIFY(r.keys("window.fullscreen").isEmpty());
        r.reset("window.fullscreen");
        QCOMPARE(r.keys("window.fullscreen"), (QStringList{"F", "F11"}));
        r.setKeys("player.mute", {"M"}); // back to the default: no override left
        QVERIFY(!r.customized("player.mute"));
    }

    void resetAll()
    {
        ActionRegistry r(file());
        auto acts = sample();
        for (auto &a : acts)
            r.add(a.get());
        r.setKeys("player.mute", {"K"});
        r.setKeys("viewer.next", {"N"});
        r.resetAll();
        QCOMPARE(r.keys("player.mute"), QStringList{"M"});
        ActionRegistry again(file());
        QVERIFY(!again.customized("viewer.next"));
    }

    void conflictsFollowScopes()
    {
        ActionRegistry r(file());
        auto acts = sample();
        for (auto &a : acts)
            r.add(a.get());
        // Space plays in the player and turns the page in the viewer: different screens, no conflict
        QVERIFY(r.conflicts("player.playPause", "Space").isEmpty());
        QCOMPARE(r.conflicts("player.mute", "space"), QStringList{"player.playPause"});
        // a global key meets every screen
        QCOMPARE(r.conflicts("player.mute", "F11"), QStringList{"window.fullscreen"});
        QCOMPARE(r.conflicts("window.fullscreen", "M"), QStringList{"player.mute"});
        QVERIFY(r.conflicts("player.mute", "M").isEmpty()); // its own key
    }

    void triggerOnlyWhenEnabled()
    {
        ActionRegistry r(file());
        auto acts = sample();
        for (auto &a : acts)
            r.add(a.get());
        QVERIFY(r.trigger("player.mute"));
        QCOMPARE(acts[1]->runs, 1);
        acts[1]->enabled = false;
        QVERIFY(!r.trigger("player.mute"));
        QVERIFY(!r.trigger("nope"));
        QCOMPARE(acts[1]->runs, 1);
    }

    void destroyedActionsLeave()
    {
        ActionRegistry r(file());
        {
            FakeAction a("tmp.act", "通用", {"T"}, {"global"});
            r.add(&a);
            QCOMPARE(r.list().size(), 1);
        }
        QCOMPARE(r.list().size(), 0);
        QVERIFY(r.action("tmp.act") == nullptr);
    }

    void keyCapture()
    {
        QCOMPARE(ActionRegistry::sequenceFor(Qt::Key_Control, Qt::ControlModifier), QString());
        QCOMPARE(ActionRegistry::sequenceFor(Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier), QStringLiteral("Ctrl+Shift+K"));
        QCOMPARE(ActionRegistry::sequenceFor(Qt::Key_Plus, Qt::ShiftModifier), QStringLiteral("+"));
        QCOMPARE(ActionRegistry::sequenceFor(Qt::Key_BracketLeft, 0), QStringLiteral("["));
        QCOMPARE(ActionRegistry::sequenceFor(Qt::Key_Space, Qt::ShiftModifier), QStringLiteral("Shift+Space"));
        QCOMPARE(ActionRegistry::sequenceFor(Qt::Key_1, Qt::KeypadModifier), QStringLiteral("1"));
        QCOMPARE(ActionRegistry::normalize("ctrl+shift+p"), QStringLiteral("Ctrl+Shift+P"));
    }
};

QTEST_MAIN(TstActions)
#include "tst_actions.moc"
