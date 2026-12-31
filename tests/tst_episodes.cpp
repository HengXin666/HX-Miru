// Episode numbers from real-world anime release names, and episode ordering
#include "AnimeLibrary.h"
#include "EpisodeParser.h"
#include "testutil.h"

#include <QTemporaryDir>
#include <QtTest>

using mitemite::parseEpisode;

class TstEpisodes : public QObject
{
    Q_OBJECT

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
            QVERIFY(testutil::touch(d.filePath(n)));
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
};

QTEST_GUILESS_MAIN(TstEpisodes)
#include "tst_episodes.moc"
