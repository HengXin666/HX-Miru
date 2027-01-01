// External subtitle / audio matching: names, episode numbers, language suffixes and their order, subtitle folders
#include "ExternalTracks.h"
#include "testutil.h"

#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

using namespace mitemite::external;

class TstExternalTracks : public QObject
{
    Q_OBJECT

    static QStringList paths(const QList<Track> &tracks)
    {
        QStringList out;
        for (const Track &t : tracks)
            out << t.path;
        return out;
    }

private slots:
    void languageSuffixes_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("label");
        QTest::newRow("sc") << "Title - 01.sc.ass" << "zh-Hans" << "简体";
        QTest::newRow("tc") << "Title - 01.tc.ass" << "zh-Hant" << "繁体";
        QTest::newRow("chs") << "Title - 01.chs.ass" << "zh-Hans" << "简体";
        QTest::newRow("cht upper") << "Title - 01.CHT.ass" << "zh-Hant" << "繁体";
        QTest::newRow("gb") << "Title - 01.gb.srt" << "zh-Hans" << "简体";
        QTest::newRow("big5") << "Title - 01.big5.srt" << "zh-Hant" << "繁体";
        QTest::newRow("zh-Hans") << "Movie.zh-Hans.srt" << "zh-Hans" << "简体";
        QTest::newRow("zh-TW") << "Movie.zh-TW.srt" << "zh-Hant" << "繁体";
        QTest::newRow("jp") << "Title - 01.jp.ass" << "ja" << "日文";
        QTest::newRow("sc&jp") << "Title - 01.sc&jp.ass" << "zh-Hans" << "简日双语";
        QTest::newRow("chs_jp") << "Title - 01.chs_jp.ass" << "zh-Hans" << "简日双语";
        QTest::newRow("jpsc glued") << "Title - 01.jpsc.ass" << "zh-Hans" << "日简双语";
        QTest::newRow("two dotted") << "Title - 01.jp.tc.ass" << "zh-Hant" << "日繁双语";
        QTest::newRow("简日") << "Title - 01.简日.ass" << "zh-Hans" << "简日双语";
        QTest::newRow("繁体") << "Title - 01.繁体.ass" << "zh-Hant" << "繁体";
        QTest::newRow("bracket CHS") << "[Group] Title [01][CHS].ass" << "zh-Hans" << "简体";
        QTest::newRow("bracket 繁日") << "[Group] Title [01][繁日].ass" << "zh-Hant" << "繁日双语";
        QTest::newRow("en") << "Movie.en.srt" << "en" << "英文";
        QTest::newRow("none") << "Title - 01.ass" << "" << "";
        QTest::newRow("word is not a tag") << "Dr.Stone - 01.ass" << "" << "";
        QTest::newRow("mka") << "Title - 01.jp.mka" << "ja" << "日文";
    }
    void languageSuffixes()
    {
        QFETCH(QString, name);
        QFETCH(QString, code);
        QFETCH(QString, label);
        const Lang l = guessLang(name);
        QCOMPARE(l.code, code);
        QCOMPARE(l.label, label);
    }

    void trackLanguage()
    {
        QCOMPARE(trackLang("chi", "简体中文"), QStringLiteral("zh-Hans"));
        QCOMPARE(trackLang("chi", "繁體中文"), QStringLiteral("zh-Hant"));
        QCOMPARE(trackLang("zho", ""), QStringLiteral("zh"));
        QCOMPARE(trackLang("jpn", "日语"), QStringLiteral("ja"));
        QCOMPARE(trackLang("", "简体 (外挂)"), QStringLiteral("zh-Hans"));
        QCOMPARE(trackLang("", "Japanese"), QStringLiteral("ja"));
        QCOMPARE(trackLang("fre", ""), QStringLiteral("fre"));
    }

    void sameNameWithLanguageSuffixes()
    {
        const QString v = "[Nekomoe] Sousou no Frieren - 01 [1080p].mkv";
        const QStringList videos{v, "[Nekomoe] Sousou no Frieren - 02 [1080p].mkv"};
        const QStringList cands{"[Nekomoe] Sousou no Frieren - 01 [1080p].jp.ass",
                                "[Nekomoe] Sousou no Frieren - 01 [1080p].tc.ass",
                                "[Nekomoe] Sousou no Frieren - 01 [1080p].sc.ass",
                                "[Nekomoe] Sousou no Frieren - 02 [1080p].sc.ass",
                                "[Nekomoe] Sousou no Frieren - 01 [1080p].mka", "cover.jpg", "notes.txt"};
        const QList<Track> got = match(v, videos, cands);
        // 简体 before 繁体 before 日文, audio last; episode 02 left to its own video
        QCOMPARE(paths(got), (QStringList{"[Nekomoe] Sousou no Frieren - 01 [1080p].sc.ass",
                                          "[Nekomoe] Sousou no Frieren - 01 [1080p].tc.ass",
                                          "[Nekomoe] Sousou no Frieren - 01 [1080p].jp.ass",
                                          "[Nekomoe] Sousou no Frieren - 01 [1080p].mka"}));
        QCOMPARE(got[0].lang.label, QStringLiteral("简体"));
        QCOMPARE(got[3].kind, Kind::Audio);
        QCOMPARE(got[3].lang.code, QString());
    }

    void shorterSubtitleName()
    {
        const QString v = "Title - 01 [1080p][HEVC].mkv";
        const QStringList videos{v, "Title - 10 [1080p][HEVC].mkv"};
        // "Title - 1" is not a prefix of "Title - 10 ...", but its number still makes it episode 1's
        const QList<Track> got = match(v, videos, {"Title - 01.chs.ass", "Title - 1.ass", "Title - 10.chs.ass"});
        QCOMPARE(paths(got), (QStringList{"Title - 01.chs.ass", "Title - 1.ass"}));
    }

    void fuzzyContains()
    {
        // mpv's sub-auto=fuzzy: the subtitle name contains the video's
        const QString v = "Title - 03.mkv";
        QCOMPARE(paths(match(v, {v, "Title - 04.mkv"}, {"[字幕组] Title - 03 [简体].ass"})),
                 QStringList{"[字幕组] Title - 03 [简体].ass"});
    }

    void episodeNumberWhenNamesDiffer()
    {
        const QString v = "[Group] Bocchi the Rock! - 05 [WebRip 1080p HEVC-10bit AAC][ABCD1234].mkv";
        const QStringList videos{v, "[Group] Bocchi the Rock! - 06 [WebRip 1080p HEVC-10bit AAC][EF567890].mkv"};
        const QStringList cands{"Bocchi the Rock! 第05话.sc.ass", "Bocchi the Rock! 第06话.sc.ass",
                                "Bocchi.S01E05.tc.srt", "Bocchi.S02E05.tc.srt"};
        QCOMPARE(paths(match(v, videos, cands)), (QStringList{"Bocchi the Rock! 第05话.sc.ass", "Bocchi.S01E05.tc.srt"}));
    }

    void episodeAmbiguousAcrossSeries()
    {
        // two shows share episode 01 in one folder: numbers alone do not decide
        const QString v = "Show A - 01.mkv";
        QVERIFY(match(v, {v, "Show B - 01.mkv"}, {"B 01.sc.ass"}).isEmpty());
        // but the name still does
        QCOMPARE(paths(match(v, {v, "Show B - 01.mkv"}, {"Show A - 01.sc.ass", "Show B - 01.sc.ass"})),
                 QStringList{"Show A - 01.sc.ass"});
    }

    void onlyVideoTakesEverySubtitle()
    {
        const QString v = "Your Name (2016) [BD 1080p].mkv";
        QCOMPARE(paths(match(v, {v}, {"Kimi no Na wa.chs.ass", "Kimi no Na wa.cht.ass", "OST.flac"})),
                 (QStringList{"Kimi no Na wa.chs.ass", "Kimi no Na wa.cht.ass"}));
    }

    void vobsubIdxOnly()
    {
        const QString v = "Movie.mkv";
        QCOMPARE(paths(match(v, {v}, {"Movie.idx", "Movie.sub"})), QStringList{"Movie.idx"});
    }

    void folderTagsLanguage()
    {
        const QString v = "Title - 01.mkv";
        const QList<Track> got = match(v, {v, "Title - 02.mkv"}, {"TC/Title - 01.ass", "SC/Title - 01.ass"});
        QCOMPARE(paths(got), (QStringList{"SC/Title - 01.ass", "TC/Title - 01.ass"}));
        QCOMPARE(got[0].lang.code, QStringLiteral("zh-Hans"));
    }

    void scanFolder()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QDir d(tmp.path());
        QVERIFY(d.mkpath("Subs"));
        QVERIFY(d.mkpath("Extras"));
        for (const char *f : {"Show - 01.mkv", "Show - 02.mkv", "Show - 01.sc.ass", "Subs/Show - 01.tc.ass",
                              "Subs/Show - 02.tc.ass", "Extras/Show - 01.jp.ass", "Show - 01.mka"})
            QVERIFY(testutil::touch(d.filePath(f)));
        const QList<Track> got = scan(d.filePath("Show - 01.mkv"));
        QCOMPARE(paths(got), (QStringList{d.filePath("Show - 01.sc.ass"), d.filePath("Subs/Show - 01.tc.ass"),
                                          d.filePath("Show - 01.mka")}));
        QVERIFY(scan(d.filePath("missing/x.mkv")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstExternalTracks)
#include "tst_externaltracks.moc"
