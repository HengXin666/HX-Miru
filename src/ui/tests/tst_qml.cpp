// The app's QML loaded from the source tree over a real App (MiteMiteApp, settings in a throwaway file):
// 效果弹窗 — the bar button's toggle() opens and pins it, a click on a row or on its switch switches once, the OSD names
// the effect (was: toggle(undefined) → 「undefined 关」, and a click on the switch switched twice);
// 出错面板 — hidden without an error, shows the plain title and hint, 返回 and 下一个 send their signals, no 下一个 without a next file
#include "MiteMiteApp.h"

#include <HxUi/HxUi.h>

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest>

class TstQml : public QObject
{
    Q_OBJECT
    std::unique_ptr<mitemite::MiteMiteApp> m_app;

    struct Scene
    {
        QQmlEngine engine;
        std::unique_ptr<QObject> root;
        QQuickWindow *window = nullptr;
        // by the visual tree: Repeater delegates are not QObject children of what they show in
        QQuickItem *item(const QString &name) const { return find(window->contentItem(), name); }
        static QQuickItem *find(QQuickItem *at, const QString &name)
        {
            if (at->objectName() == name)
                return at;
            for (QQuickItem *c : at->childItems())
                if (QQuickItem *hit = find(c, name))
                    return hit;
            return nullptr;
        }
    };

    // a Window around the snippet, resolved next to the app's QML files (so EffectsPopup, effects.js are found)
    bool load(Scene &s, const QByteArray &body)
    {
        QQmlComponent c(&s.engine);
        c.setData("import QtQuick\nimport HxUi\nimport HxMiteMite.App\n"
                  "Window { width: 900; height: 700; visible: true\n" + body + "\n}\n",
                  QUrl::fromLocalFile(QStringLiteral(MITEMITE_QML_DIR "/tst_qml_scene.qml")));
        s.root.reset(c.create());
        if (!s.root) {
            qWarning().noquote() << c.errorString();
            return false;
        }
        s.window = qobject_cast<QQuickWindow *>(s.root.get());
        return s.window && QTest::qWaitForWindowExposed(s.window);
    }
    static void click(Scene &s, QQuickItem *it)
    {
        QTest::mouseClick(s.window, Qt::LeftButton, {}, it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint());
    }

private slots:
    void initTestCase()
    {
        mitemite::StartOptions o;
        o.shooting = true; // a temp ini, cleared
        m_app = std::make_unique<mitemite::MiteMiteApp>(o);
        qmlRegisterSingletonInstance("HxMiteMite.App", 1, 0, "App", m_app.get());
    }

    void effectsPopupSwitchesOnce()
    {
        Scene s;
        QVERIFY(load(s, R"(
            property var said: []
            function barClick() { popup.toggle(); } // as EffectsButton calls it, from QML
            Item { id: trigger; objectName: "trigger"; property bool hovered: false; x: 400; y: 650; width: 40; height: 30 }
            EffectsPopup {
                id: popup
                objectName: "popup"
                trigger: trigger
                kind: "anime"
                mpv: ({ compare: false, effects: [{ key: "audioFx", state: "off", text: "" }, { key: "hwdec", state: "on", text: "" }] })
                osd: QtObject { function show(text, icon) { said.push(text); } }
            }
        )"));
        QObject *popup = s.root->findChild<QObject *>(QStringLiteral("popup"));
        QVERIFY(popup);

        QMetaObject::invokeMethod(s.root.get(), "barClick"); // the bar button
        QTRY_VERIFY(popup->property("opened").toBool());
        QVERIFY(popup->property("pinned").toBool());
        QVERIFY(s.root->property("said").toList().isEmpty()); // no 「undefined 关」

        const QString kind = QStringLiteral("anime"), fx = QStringLiteral("audioFx");
        const QString before = m_app->effectFor(kind, fx);
        QQuickItem *sw = s.item(QStringLiteral("switch-audioFx"));
        QQuickItem *row = s.item(QStringLiteral("effect-audioFx"));
        QVERIFY(sw && row);
        QTRY_VERIFY(sw->isVisible() && sw->opacity() > 0);

        click(s, sw); // on the switch: once, not twice
        QTRY_VERIFY(m_app->effectFor(kind, fx) != before);
        QTest::qWait(100);
        const QString after = m_app->effectFor(kind, fx);
        QCOMPARE(after == QStringLiteral("off"), before != QStringLiteral("off"));
        QTRY_COMPARE(sw->property("checked").toBool(), after != QStringLiteral("off"));

        QTest::mouseClick(s.window, Qt::LeftButton, {}, row->mapToScene(QPointF(30, row->height() / 2)).toPoint());
        QTRY_COMPARE(m_app->effectFor(kind, fx), before); // on the row: back once
        QTRY_COMPARE(sw->property("checked").toBool(), before != QStringLiteral("off"));

        const QVariantList said = s.root->property("said").toList();
        QCOMPARE(said.size(), 2);
        for (const QVariant &t : said) {
            QVERIFY2(t.toString().startsWith(QStringLiteral("音效")), qPrintable(t.toString()));
            QVERIFY(!t.toString().contains(QStringLiteral("undefined")));
        }
        QVERIFY(popup->property("opened").toBool()); // still pinned

        QMetaObject::invokeMethod(s.root.get(), "barClick");
        QTRY_VERIFY(!popup->property("opened").toBool());
    }

    void errorPanel()
    {
        Scene s;
        QVERIFY(load(s, R"(
            PlaybackErrorPanel { objectName: "panel"; anchors.fill: parent; fileName: "fake.mkv" }
        )"));
        QQuickItem *panel = s.item(QStringLiteral("panel"));
        QVERIFY(panel);
        QVERIFY(!panel->isVisible());
        QSignalSpy back(panel, SIGNAL(backRequested()));
        QSignalSpy next(panel, SIGNAL(nextRequested()));

        panel->setProperty("error", QVariantMap{{QStringLiteral("title"), QStringLiteral("无法识别的文件")},
                                                {QStringLiteral("hint"), QStringLiteral("它可能不是视频")},
                                                {QStringLiteral("detail"), QStringLiteral("Failed to recognize file format.")}});
        panel->setProperty("nextName", QStringLiteral("ep02.mkv"));
        QTRY_VERIFY(panel->isVisible());
        QQuickItem *backButton = s.item(QStringLiteral("errorBack"));
        QQuickItem *nextButton = s.item(QStringLiteral("errorNext"));
        QVERIFY(backButton && nextButton);
        QTRY_VERIFY(nextButton->isVisible());
        click(s, backButton);
        QTRY_COMPARE(back.count(), 1);
        click(s, nextButton);
        QTRY_COMPARE(next.count(), 1);

        panel->setProperty("nextName", QString());
        QTRY_VERIFY(!nextButton->isVisible());
        panel->setProperty("error", QVariantMap());
        QTRY_VERIFY(!panel->isVisible());
    }
};

QTEST_MAIN(TstQml)
#include "tst_qml.moc"
