// Episode numbers from real-world anime release names, and episode ordering
#include "AnimeLibrary.h"
#include "EpisodeParser.h"
#include "MediaSniff.h"
#include "testutil.h"

#include <QTemporaryDir>
#include <QtTest>

using mitemite::parseEpisode;

class TstEpisodes : public QObject
{
    Q_OBJECT

    static constexpr char kMkv[] = "\x1a\x45\xdf\xa3\x01\x00\x00\x00";
    static QByteArray mp4() { return QByteArray("\x00\x00\x00\x20" "ftypisom", 12); }

private slots:
    void parse_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<double>("episode");
        QTest::addColumn<int>("season");
        QTest::addColumn<bool>("special");
        auto row = [](const char *tag, const QString &n, double ep, int s = 1, bool sp = false) {
            QTest::newRow(tag) << n << ep << s << sp;
        };
        row("dash group", "[SubsPlease] Sousou no Frieren - 01 (1080p) [F02B9CEE].mkv", 1);
        row("dash v2", "[Erai-raws] Kusuriya no Hitorigoto - 05v2 [1080p][Multiple Subtitle].mkv", 5);
        row("dash end", "[Group] Bocchi the Rock! - 12 END [1080p].mkv", 12);
        row("dash recap", "[Group] Title - 07.5 [720p].mkv", 7.5);
        row("number title", "[Group] 86 - Eighty Six - 05 [1080p].mkv", 5);
        row("season word", "[Group] Mushoku Tensei 2nd Season - 03 (BD 1080p).mkv", 3, 2);
        row("year in title", "[Group] Trigun Stampede (2023) - 04 [x265].mkv", 4);
        row("SxxEyy", "Spy.x.Family.S02E10.1080p.WEB-DL.mkv", 10, 2);
        row("SxxEyy space", "Frieren S01 E28.mkv", 28, 1);
        row("brackets lilith", "[Lilith-Raws] Oshi no Ko - 11 [Baha][WEB-DL][1080p][AVC AAC][CHT][MP4].mp4", 11);
        row("brackets vcb", "[VCB-Studio] Yuru Camp [03][Ma10p_1080p][x265_flac].mkv", 3);
        row("brackets cn", QStringLiteral("[桜都字幕组][间谍过家家][08][1080P][简繁内封].mp4"), 8);
        row("fullwidth brackets", QStringLiteral("【喵萌奶茶屋】★01月新番★[葬送的芙莉莲][17][1080p][简日双语].mp4"),
            17);
        row("cn episode", QStringLiteral("间谍过家家 第01话.mp4"), 1);
        row("cn numeral", QStringLiteral("进击的巨人 第十二話.mkv"), 12);
        row("cn season", QStringLiteral("某科学的超电磁炮 第三季 第05集.mkv"), 5, 3);
        row("EP", "Title EP01 [1080p].mkv", 1);
        row("Ep dot", "Title Ep.12.mkv", 12);
        row("E only", "Title.E03.720p.mkv", 3);
        row("underscores", "Title_-_08_[1080p].mkv", 8);
        row("special SP", "[Group] Title - SP02 [1080p].mkv", 2, 1, true);
        row("special OVA", "[Group] Title OVA [1080p].mkv", 0, 1, true);
        row("plain number", "Title 09.mp4", 9);
    }

    void parse()
    {
        QFETCH(QString, name);
        QFETCH(double, episode);
        QFETCH(int, season);
        QFETCH(bool, special);
        const mitemite::EpisodeInfo info = parseEpisode(name);
        QCOMPARE(info.episode, episode);
        QCOMPARE(info.season, season);
        QCOMPARE(info.special, special);
    }

    void chineseNumerals()
    {
        QCOMPARE(mitemite::chineseNumber(u"十"), 10);
        QCOMPARE(mitemite::chineseNumber(u"十二"), 12);
        QCOMPARE(mitemite::chineseNumber(u"二十五"), 25);
        QCOMPARE(mitemite::chineseNumber(u"一百零八"), 108);
        QCOMPARE(mitemite::chineseNumber(u"两"), 2);
        QCOMPARE(mitemite::chineseNumber(u"abc"), -1);
    }

    void ordering()
    {
        const QStringList in{"[G] T - 10 [1080p].mkv", "[G] T - SP01 [1080p].mkv", "[G] T - 02 [1080p].mkv",
                             "readme-cut.mkv",         "[G] T - 01 [1080p].mkv",   "[G] T - 07.5 [1080p].mkv"};
        const QStringList want{"[G] T - 01 [1080p].mkv", "[G] T - 02 [1080p].mkv",   "[G] T - 07.5 [1080p].mkv",
                               "[G] T - 10 [1080p].mkv", "[G] T - SP01 [1080p].mkv", "readme-cut.mkv"};
        QCOMPARE(mitemite::orderEpisodes(in), want);
    }

    void libraryProgress()
    {
        QTemporaryDir media;
        QTemporaryDir state;
        const QDir d(media.path());
        for (const char *n : {"[G] T - 03.mkv", "[G] T - 01.mkv", "[G] T - 02.mkv", "cover.jpg"})
            QVERIFY(testutil::touch(d.filePath(n), kMkv));
        mitemite::AnimeLibrary lib(nullptr, state.path());
        lib.setFolder(media.path());
        QCOMPARE(lib.episodes().size(), 3);
        QCOMPARE(lib.continuePath(), d.filePath("[G] T - 01.mkv"));
        lib.saveProgress(d.filePath("[G] T - 01.mkv"), 1400, 1420); // near the end: finished
        QCOMPARE(lib.continuePath(), d.filePath("[G] T - 02.mkv"));
        lib.saveProgress(d.filePath("[G] T - 02.mkv"), 300, 1420);
        QCOMPARE(lib.resumePosition(d.filePath("[G] T - 02.mkv")), 300.0);
        QCOMPARE(lib.nextEpisode(d.filePath("[G] T - 02.mkv")), d.filePath("[G] T - 03.mkv"));

        mitemite::AnimeLibrary again(nullptr, state.path()); // reads progress.json back
        again.setFolder(media.path());
        QCOMPARE(again.continuePath(), d.filePath("[G] T - 02.mkv"));
        QVERIFY(QFile::exists(state.path() + "/progress.json"));
        again.markFinished(d.filePath("[G] T - 02.mkv"));
        QCOMPARE(again.continuePath(), d.filePath("[G] T - 03.mkv"));
    }

    void containerSignatures()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        const auto check = [&](const char *name, const QByteArray &data) {
            testutil::touch(d.filePath(name), data);
            return mitemite::containerMatches(d.filePath(name));
        };
        QVERIFY(check("ok.mkv", kMkv));
        QVERIFY(check("ok.mp4", mp4()));
        QVERIFY(check("ok.avi", QByteArray("RIFF\x10\x00\x00\x00" "AVI LIST", 16)));
        QVERIFY(check("ok.ts", QByteArray("\x47\x40\x00\x10", 4)));
        QVERIFY(check("other.rmvb", "anything")); // no signature known: kept
        QVERIFY(!check("fake.mkv", "this is not a video\n"));
        QVERIFY(!check("nohead.mp4", QByteArray("\xc1\x88\x4e\x22\x1a\xa2\xed\x12\x8c\x11\xc8\x06", 12)));
        QVERIFY(!check("empty.mp4", QByteArray()));
        QVERIFY(!mitemite::containerMatches(d.filePath("missing.mkv")));
    }

    // Only a folder that reads as a series plays on by itself; broken files are never episodes
    void seriesAndBrokenFiles()
    {
        QTemporaryDir state;
        QTemporaryDir show;
        const QDir s(show.path());
        for (const char *n : {"[G] T - 01.mkv", "[G] T - 02.mkv", "[G] T - 03.mkv"})
            QVERIFY(testutil::touch(s.filePath(n), kMkv));
        QVERIFY(testutil::touch(s.filePath("[G] T - 04.mkv"), "this is not a video"));
        mitemite::AnimeLibrary lib(nullptr, state.path());
        lib.setFolder(show.path());
        QCOMPARE(lib.episodes().size(), 3);
        QVERIFY(lib.series());
        QCOMPARE(lib.nextEpisode(s.filePath("[G] T - 03.mkv")), QString());
        QCOMPARE(lib.nextEpisode(s.filePath("[G] T - 04.mkv")), QString());
        lib.markBroken(s.filePath("[G] T - 02.mkv")); // it failed to open
        QCOMPARE(lib.episodePaths(), (QStringList{s.filePath("[G] T - 01.mkv"), s.filePath("[G] T - 03.mkv")}));
        QCOMPARE(lib.nextEpisode(s.filePath("[G] T - 01.mkv")), s.filePath("[G] T - 03.mkv"));
        QCOMPARE(lib.nextEpisode(s.filePath("[G] T - 02.mkv")), s.filePath("[G] T - 03.mkv")); // 下一个 after it failed
        lib.rescan();
        QCOMPARE(lib.episodes().size(), 2); // stays out for the session

        QTemporaryDir misc; // a folder of unrelated videos
        const QDir m(misc.path());
        for (const char *n : {"h264_1080p.mp4", "vertical_short.mp4", "vfr.mkv", "multi_track.mkv"})
            QVERIFY(testutil::touch(m.filePath(n), QByteArray(n).endsWith("mkv") ? QByteArray(kMkv) : mp4()));
        lib.setFolder(misc.path());
        QCOMPARE(lib.episodes().size(), 4);
        QVERIFY(!lib.series());

        QTemporaryDir one; // a single episode is not a series either
        QVERIFY(testutil::touch(QDir(one.path()).filePath("[G] T - 01.mkv"), kMkv));
        lib.setFolder(one.path());
        QVERIFY(!lib.series());
    }

    // 即将播放 shows in the last tenth, 3 to 20 s, and never most of a short clip (was: at least 5 s, all of a 3 s one)
    void upNextLead()
    {
        using mitemite::AnimeLibrary;
        QCOMPARE(AnimeLibrary::upNextLead(1440), 20.0);
        QCOMPARE(AnimeLibrary::upNextLead(100), 10.0);
        QCOMPARE(AnimeLibrary::upNextLead(20), 3.0);
        QCOMPARE(AnimeLibrary::upNextLead(12), 3.0);
        QCOMPARE(AnimeLibrary::upNextLead(3), 0.75);
    }
};

QTEST_GUILESS_MAIN(TstEpisodes)
#include "tst_episodes.moc"
