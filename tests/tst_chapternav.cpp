// 上一章 / 下一章 targets from an mpv chapter-list
#include "ChapterNav.h"
#include "MpvCore.h"
#include "testutil.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using mitemite::ChapterNav;

namespace {

// the shot fixture's episode: 冷开场 0 s, OP 5 s, 本篇 12 s, 30 s long
QVariantList episode()
{
    auto ch = [](double t, const char *title) { return QVariantMap{{"time", t}, {"title", QString::fromUtf8(title)}}; };
    return {ch(0, "冷开场"), ch(5, "OP"), ch(12, "本篇")};
}

} // namespace

class TstChapterNav : public QObject
{
    Q_OBJECT

private slots:
    void jumps_data()
    {
        QTest::addColumn<double>("position");
        QTest::addColumn<int>("dir");
        QTest::addColumn<int>("index");
        QTest::addColumn<QString>("title");
        auto row = [](const char *tag, double pos, int dir, int index, const char *title) {
            QTest::newRow(tag) << pos << dir << index << QString::fromUtf8(title);
        };
        row("next from the cold open", 1, 1, 1, "OP");
        row("next from inside OP", 6.2, 1, 2, "本篇");
        row("a blink before a start counts as there", 11.9, 1, -1, "");
        row("next right after landing on a start", 12.1, 1, -1, "");
        row("next in the last chapter", 20, 1, -1, "");
        row("prev deep in a chapter restarts it", 20, -1, 2, "本篇");
        row("prev in a chapter's first seconds goes back", 13, -1, 1, "OP");
        row("prev right after landing on a start", 12.1, -1, 1, "OP");
        row("prev in the first chapter's first seconds", 2, -1, -1, "");
        row("prev deep in the first chapter", 4, -1, 0, "冷开场");
    }
    void jumps()
    {
        QFETCH(double, position);
        QFETCH(int, dir);
        QFETCH(int, index);
        QFETCH(QString, title);
        const QVariantMap t = ChapterNav().target(episode(), position, dir);
        QCOMPARE(t.value("index").toInt(), index);
        QCOMPARE(t.value("title").toString(), title);
        QCOMPARE(t.value("count").toInt(), 3);
        if (index >= 0)
            QCOMPARE(t.value("time").toDouble(), episode().at(index).toMap().value("time").toDouble());
    }

    void noChapters()
    {
        const QVariantMap t = ChapterNav().target({}, 10, 1);
        QCOMPARE(t.value("index").toInt(), -1);
        QCOMPARE(t.value("count").toInt(), 0);
    }

    // a chapter list out of order, or with an entry lacking a time, still jumps in time order
    void unsortedAndBroken()
    {
        const QVariantList list{QVariantMap{{"time", 600.0}, {"title", "ED"}}, QVariantMap{{"title", "no time"}},
                                QVariantMap{{"time", 0.0}, {"title", "Part A"}}};
        const QVariantMap t = ChapterNav().target(list, 100, 1);
        QCOMPARE(t.value("title").toString(), QStringLiteral("ED"));
        QCOMPARE(t.value("index").toInt(), 1);
        QCOMPARE(t.value("count").toInt(), 2);
    }

    // a first chapter that starts late: before it, 上一章 has nowhere to go and 下一章 reaches it
    void beforeFirstChapter()
    {
        const QVariantList list{QVariantMap{{"time", 30.0}, {"title", "OP"}}};
        QCOMPARE(ChapterNav().target(list, 10, -1).value("index").toInt(), -1);
        QCOMPARE(ChapterNav().target(list, 10, 1).value("title").toString(), QStringLiteral("OP"));
    }

    // the real chapter-list: an mkv made by ffmpeg with the shot fixture's chapters, read back through libmpv
    void fromMpvChapterList()
    {
        QTemporaryDir dir;
        const QString video = dir.filePath("chapters.mkv");
        if (!testutil::makeChapteredVideo(video, 30, {{0, QString::fromUtf8("冷开场")}, {5, "OP"}, {12, QString::fromUtf8("本篇")}}))
            QSKIP("ffmpeg not available to make a test video");
        mitemite::MpvOptions o;
        o.headless = true;
        o.stateDir = dir.filePath("state");
        mitemite::MpvCore core(o);
        QSignalSpy loaded(&core, &mitemite::MpvCore::fileLoaded);
        core.load(video);
        QVERIFY(loaded.wait(10000));
        QTRY_COMPARE_WITH_TIMEOUT(core.chapters().size(), 3, 5000);
        const QVariantMap next = ChapterNav().target(core.chapters(), 6.2, 1);
        QCOMPARE(next.value("title").toString(), QString::fromUtf8("本篇"));
        QVERIFY(qAbs(next.value("time").toDouble() - 12.0) < 0.01);
        QCOMPARE(ChapterNav().target(core.chapters(), 13, -1).value("title").toString(), QStringLiteral("OP"));
    }
};

QTEST_GUILESS_MAIN(TstChapterNav)
#include "tst_chapternav.moc"
