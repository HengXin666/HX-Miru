// 跳过片头片尾: chapter names to intro / outro, a show's marks, and when 自动跳过 acts
#include "MpvCore.h"
#include "SkipSegments.h"
#include "testutil.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace mitemite;

Q_DECLARE_METATYPE(mitemite::SkipKind)

namespace {

QVariantList chapterList(const QList<std::pair<double, QString>> &list)
{
    QVariantList out;
    for (const auto &[t, title] : list)
        out.append(QVariantMap{{"time", t}, {"title", title}});
    return out;
}

} // namespace

class TstSkipSegments : public QObject
{
    Q_OBJECT

private slots:
    void classify_data()
    {
        QTest::addColumn<QString>("title");
        QTest::addColumn<SkipKind>("kind");
        auto row = [](const char *title, SkipKind k) { QTest::newRow(title) << QString::fromUtf8(title) << k; };
        row("OP", SkipKind::Intro);
        row("op", SkipKind::Intro);
        row("OP1", SkipKind::Intro);
        row("OP 2", SkipKind::Intro);
        row("NCOP", SkipKind::Intro);
        row("Opening", SkipKind::Intro);
        row("Opening Credits", SkipKind::Intro);
        row("Intro", SkipKind::Intro);
        row("[OP] 「アイドル」", SkipKind::Intro);
        row("OP「残酷な天使のテーゼ」", SkipKind::Intro);
        row("ノンクレジットOP", SkipKind::Intro);
        row("片头", SkipKind::Intro);
        row("片头曲", SkipKind::Intro);
        row("片頭", SkipKind::Intro);
        row("オープニング", SkipKind::Intro);
        row("ED", SkipKind::Outro);
        row("ED2", SkipKind::Outro);
        row("NCED", SkipKind::Outro);
        row("Ending", SkipKind::Outro);
        row("Outro", SkipKind::Outro);
        row("End Credits", SkipKind::Outro);
        row("Credits", SkipKind::Outro);
        row("片尾", SkipKind::Outro);
        row("片尾曲", SkipKind::Outro);
        row("エンディング", SkipKind::Outro);
        row("スタッフロール", SkipKind::Outro);
        row("Part A", SkipKind::None);
        row("本篇", SkipKind::None);
        row("冷开场", SkipKind::None);
        row("Avant", SkipKind::None);
        row("Prologue", SkipKind::None);
        row("Preview", SkipKind::None);
        row("予告", SkipKind::None);
        row("Operation Start", SkipKind::None);
        row("Top of the World", SkipKind::None);
        row("Edited Scene", SkipKind::None);
        row("Introduction", SkipKind::None);
        row("Chapter 01", SkipKind::None);
        row("", SkipKind::None);
    }
    void classify()
    {
        QFETCH(QString, title);
        QFETCH(SkipKind, kind);
        QCOMPARE(classifyChapter(title), kind);
    }

    // a typical BD episode: each named chapter ends where the next begins, the ED at the file's end
    void segmentsFromChapters()
    {
        const auto chapters = parseChapters(chapterList(
            {{0, "Avant"}, {95, "OP"}, {185, "Part A"}, {720, "Part B"}, {1290, "ED"}, {1380, "Preview"}}));
        const QList<SkipSegment> s = chapterSegments(chapters, 1420);
        QCOMPARE(s.size(), 2);
        QCOMPARE(s[0].kind, SkipKind::Intro);
        QCOMPARE(s[0].start, 95.0);
        QCOMPARE(s[0].end, 185.0);
        QCOMPARE(s[1].kind, SkipKind::Outro);
        QCOMPARE(s[1].start, 1290.0);
        QCOMPARE(s[1].end, 1380.0);
        QVERIFY(!s[0].marked);
    }

    void lastChapterRunsToTheEnd()
    {
        const auto s = chapterSegments(parseChapters(chapterList({{0, "Part A"}, {1300, "ED"}})), 1420);
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0].end, 1420.0);
    }

    void adjacentChaptersOfOneKindMerge()
    {
        const auto s = chapterSegments(parseChapters(chapterList({{0, "OP"}, {60, "OP (cont.)"}, {90, "Part A"}})), 600);
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0].start, 0.0);
        QCOMPARE(s[0].end, 90.0);
    }

    void noChaptersNoSegments() { QVERIFY(chapterSegments({}, 1420).isEmpty()); }

    // marks: the intro counts from the start, the outro from the end, so a longer episode finds the same ED
    void marksFollowOffsets()
    {
        SeriesMarks m;
        m = applyMark(m, MarkEdge::IntroStart, 95, 1420);
        QCOMPARE(m.introEnd, 95 + kDefaultSpan);
        m = applyMark(m, MarkEdge::IntroEnd, 180, 1420);
        QCOMPARE(m.introStart, 95.0);
        m = applyMark(m, MarkEdge::OutroStart, 1290, 1420);
        QCOMPARE(m.outroStartBack, 130.0);
        QCOMPARE(m.outroEndBack, 40.0); // 90 s by default
        m = applyMark(m, MarkEdge::OutroEnd, 1380, 1420);
        QCOMPARE(m.outroEndBack, 40.0);

        const auto ep2 = markedSegments(m, 1450); // 30 s longer
        QCOMPARE(ep2.size(), 2);
        QCOMPARE(ep2[0].start, 95.0);
        QCOMPARE(ep2[0].end, 180.0);
        QCOMPARE(ep2[1].start, 1320.0);
        QCOMPARE(ep2[1].end, 1410.0);
        QVERIFY(ep2[0].marked && ep2[1].marked);
    }

    void markEndBeforeStartPullsTheStart()
    {
        SeriesMarks m;
        m = applyMark(m, MarkEdge::IntroEnd, 60, 1420); // only an end: the start 90 s before, not below 0
        QCOMPARE(m.introStart, 0.0);
        QCOMPARE(m.introEnd, 60.0);
        m = applyMark(m, MarkEdge::OutroEnd, 1420, 1420); // the ED ends the file
        QCOMPARE(m.outroEndBack, 0.0);
        QCOMPARE(m.outroStartBack, kDefaultSpan);
    }

    void marksOutsideAShortFileAreDropped()
    {
        SeriesMarks m = applyMark({}, MarkEdge::IntroStart, 600, 1420);
        QVERIFY(markedSegments(m, 300).isEmpty());
        QVERIFY(markedSegments({}, 1420).isEmpty());
    }

    // chapters win per kind: an episode with an OP chapter but no ED one takes the ED from the marks
    void chaptersWinPerKind()
    {
        SeriesMarks m = applyMark({}, MarkEdge::IntroStart, 10, 1420);
        m = applyMark(m, MarkEdge::OutroStart, 1300, 1420);
        const auto s = episodeSegments(parseChapters(chapterList({{0, "Avant"}, {95, "OP"}, {185, "Part A"}})), m, 1420);
        QCOMPARE(s.size(), 2);
        QCOMPARE(s[0].start, 95.0);
        QVERIFY(!s[0].marked);
        QCOMPARE(s[1].kind, SkipKind::Outro);
        QVERIFY(s[1].marked);
    }

    void segmentAtIsHalfOpen()
    {
        const QList<SkipSegment> s{{SkipKind::Intro, 95, 185, false}};
        QCOMPARE(segmentAt(s, 94.9), -1);
        QCOMPARE(segmentAt(s, 95), 0);
        QCOMPARE(segmentAt(s, 184.9), 0);
        QCOMPARE(segmentAt(s, 185), -1); // where a skip lands is outside
    }

    void playbackVersusSeek()
    {
        const SkipSegment op{SkipKind::Intro, 95, 185, false};
        QVERIFY(enteredByPlayback(94.9, 95.05, op));
        QVERIFY(!enteredByPlayback(95.1, 95.2, op));  // already inside
        QVERIFY(!enteredByPlayback(30, 120, op));     // a seek into it
        QVERIFY(!enteredByPlayback(200, 100, op));    // a seek back to rewatch it
        QVERIFY(!enteredByPlayback(94, 190, op));     // past it
        const SkipSegment coldOp{SkipKind::Intro, 0, 90, false};
        QVERIFY(enteredByPlayback(-1, 0.1, coldOp));  // a new file opening on its OP
        QVERIFY(!enteredByPlayback(-1, 40, coldOp));  // resumed in the middle of it
    }

    void modesPersistAndDefaultToAsk()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath("hx-mitemite.ini");
        {
            SkipStore store(nullptr, ini, dir.path());
            QCOMPARE(store.introMode(), QStringLiteral("ask"));
            QCOMPARE(store.outroMode(), QStringLiteral("ask"));
            QSignalSpy spy(&store, &SkipStore::modesChanged);
            store.setIntroMode("skip");
            store.setOutroMode("off");
            store.setOutroMode("off");
            QCOMPARE(spy.count(), 2);
        }
        SkipStore again(nullptr, ini, dir.path());
        QCOMPARE(again.mode(SkipKind::Intro), SkipMode::Skip);
        QCOMPARE(again.mode(SkipKind::Outro), SkipMode::Off);
        again.setIntroMode("nonsense");
        QCOMPARE(again.introMode(), QStringLiteral("ask"));
    }

    void marksPersistPerShow()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath("hx-mitemite.ini");
        const QString show = dir.filePath("show");
        {
            SkipStore store(nullptr, ini, dir.path());
            store.setMarks(show, applyMark({}, MarkEdge::IntroStart, 95, 1420));
            QVERIFY(QFile::exists(store.marksFile()));
        }
        SkipStore again(nullptr, ini, dir.path());
        QCOMPARE(again.marks(show).introStart, 95.0);
        QVERIFY(again.marks(dir.filePath("other")).empty());
        again.setMarks(show, {});
        QVERIFY(SkipStore(nullptr, ini, dir.path()).marks(show).empty());
    }

    // the planner as the player drives it: a marked show's next episode, playback into its OP with 自动跳过 on
    void plannerMarksAndAutoSkip()
    {
        QTemporaryDir dir;
        SkipStore store(nullptr, dir.filePath("hx-mitemite.ini"), dir.path());
        const QString show = dir.filePath("show");
        SkipPlanner ep1(nullptr, &store);
        ep1.setPath(show + "/ep01.mkv");
        ep1.setDuration(1420);
        ep1.setPosition(95);
        QVERIFY(!ep1.hasMarks());
        ep1.mark("introStart");
        ep1.setPosition(180);
        ep1.mark("introEnd");
        QVERIFY(ep1.hasMarks());
        QVERIFY(ep1.current().isEmpty()); // the end mark is where a skip lands: outside
        ep1.setPosition(150);
        QCOMPARE(ep1.current().value("kind").toString(), QStringLiteral("intro"));
        QCOMPARE(ep1.current().value("mode").toString(), QStringLiteral("ask"));
        QVERIFY(ep1.current().value("marked").toBool());

        store.setIntroMode("skip");
        SkipPlanner ep2(nullptr, &store);
        QSignalSpy skip(&ep2, &SkipPlanner::autoSkip);
        ep2.setPath(show + "/ep02.mkv");
        ep2.setDuration(1440);
        QCOMPARE(ep2.segments().size(), 1);
        ep2.setPosition(94.8);
        ep2.setPosition(95.1);
        QCOMPARE(skip.count(), 1);
        QCOMPARE(skip.first().first().toMap().value("end").toDouble(), 180.0);
        ep2.setPosition(120); // a seek back into it later: left alone
        ep2.setPosition(30);
        ep2.setPosition(100);
        QCOMPARE(skip.count(), 1);

        ep1.clearMarks();
        QVERIFY(ep2.segments().isEmpty()); // the shared store told every planner of the show
    }

    void plannerUsesChapters()
    {
        QTemporaryDir dir;
        SkipStore store(nullptr, dir.filePath("hx-mitemite.ini"), dir.path());
        SkipPlanner p(nullptr, &store);
        QSignalSpy cur(&p, &SkipPlanner::currentChanged);
        p.setPath(dir.filePath("show/ep.mkv"));
        p.setChapters(chapterList({{0, QString::fromUtf8("冷开场")}, {5, "OP"}, {12, QString::fromUtf8("本篇")}}));
        p.setDuration(30);
        p.setPosition(6.2);
        QCOMPARE(p.current().value("kind").toString(), QStringLiteral("intro"));
        QCOMPARE(p.current().value("end").toDouble(), 12.0);
        QVERIFY(!p.current().value("marked").toBool());
        p.setPosition(12);
        QVERIFY(p.current().isEmpty());
        QVERIFY(cur.count() >= 2);
    }
    // end to end: ffmpeg writes a BD-style episode's chapters into an mkv, libmpv reads chapter-list back, the planner
    // finds OP and ED (ED running to the end) in it
    void fromMpvChapterList()
    {
        QTemporaryDir dir;
        const QString video = dir.filePath("show/ep01.mkv");
        QDir().mkpath(dir.filePath("show"));
        if (!testutil::makeChapteredVideo(video, 40, {{0, "Avant"}, {4, QString::fromUtf8("OP「テスト」")}, {10, "Part A"},
                                                      {30, "ED"}, {36, QString::fromUtf8("予告")}}))
            QSKIP("ffmpeg not available to make a test video");
        mitemite::MpvOptions o;
        o.headless = true;
        o.stateDir = dir.filePath("state");
        mitemite::MpvCore core(o);
        QSignalSpy loaded(&core, &mitemite::MpvCore::fileLoaded);
        core.load(video);
        QVERIFY(loaded.wait(10000));
        QTRY_COMPARE_WITH_TIMEOUT(core.chapters().size(), 5, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(core.duration() > 39, 5000);

        SkipStore store(nullptr, dir.filePath("hx-mitemite.ini"), dir.path());
        SkipPlanner p(nullptr, &store);
        p.setPath(video);
        p.setChapters(core.chapters());
        p.setDuration(core.duration());
        const auto s = p.segments();
        QCOMPARE(s.size(), 2);
        QCOMPARE(s[0].kind, SkipKind::Intro);
        QVERIFY(qAbs(s[0].start - 4) < 0.01 && qAbs(s[0].end - 10) < 0.01);
        QCOMPARE(s[1].kind, SkipKind::Outro);
        QVERIFY(qAbs(s[1].start - 30) < 0.01 && qAbs(s[1].end - 36) < 0.01);
    }
};

QTEST_GUILESS_MAIN(TstSkipSegments)
#include "tst_skipsegments.moc"
