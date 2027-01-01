// 按番剧记住: what one episode remembers, the next one of the same folder gets back; picking "the same track"
#include "SeriesMemory.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using mitemite::SeriesMemory;
using mitemite::TrackPref;

namespace {

QVariantMap track(int id, const QString &lang, const QString &title, bool external = false)
{
    return {{"id", id}, {"lang", lang}, {"title", title}, {"external", external}, {"selected", false}};
}

} // namespace

class TstSeriesMemory : public QObject
{
    Q_OBJECT

private slots:
    void nextEpisodeGetsWhatTheLastRemembered()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString ep1 = tmp.filePath("Frieren/Frieren - 01.mkv");
        const QString ep2 = tmp.filePath("Frieren/Frieren - 02.mkv");
        const QString other = tmp.filePath("Bocchi/Bocchi - 01.mkv");
        {
            SeriesMemory m(nullptr, tmp.path());
            QVERIFY(m.recall(ep1).isEmpty());
            m.remember(ep1, "audio", track(2, "jpn", "日语"));
            m.remember(ep1, "sub", track(5, "", "简体 (外挂)", true));
            m.remember(ep1, "subDelay", -0.3);
            m.remember(ep1, "volume", 80.0);
            m.remember(ep1, "speed", 1.25);
        }
        // a new instance, as after a restart, reads it back from series.json
        SeriesMemory m(nullptr, tmp.path());
        QVERIFY(QFile::exists(m.filePath()));
        const QVariantMap r = m.recall(ep2);
        QCOMPARE(r.value("audio").toMap().value("lang").toString(), QStringLiteral("ja"));
        QCOMPARE(r.value("audio").toMap().value("title").toString(), QStringLiteral("日语"));
        QCOMPARE(r.value("sub").toMap().value("lang").toString(), QStringLiteral("zh-Hans"));
        QVERIFY(r.value("sub").toMap().value("external").toBool());
        QCOMPARE(r.value("subDelay").toDouble(), -0.3);
        QCOMPARE(r.value("volume").toDouble(), 80.0);
        QCOMPARE(r.value("speed").toDouble(), 1.25);
        // another folder is another series
        QVERIFY(m.recall(other).isEmpty());
    }

    void onlyWhatWasSetComesBack()
    {
        QTemporaryDir tmp;
        SeriesMemory m(nullptr, tmp.path());
        const QString ep = tmp.filePath("S/ep1.mkv");
        m.remember(ep, "speed", 1.5);
        const QVariantMap r = m.recall(ep);
        QCOMPARE(r.keys(), QStringList{"speed"});
        m.remember(ep, "nonsense", 1);
        m.remember(ep, "volume", "loud");
        QCOMPARE(m.recall(ep).keys(), QStringList{"speed"});
    }

    void subtitlesOffIsRemembered()
    {
        QTemporaryDir tmp;
        SeriesMemory m(nullptr, tmp.path());
        const QString ep = tmp.filePath("S/ep1.mkv");
        m.remember(ep, "sub", QVariant());
        QVERIFY(m.recall(ep).value("sub").toMap().value("off").toBool());
        const QVariantList tracks{track(1, "chi", "简体中文"), track(2, "chi", "繁體中文")};
        QCOMPARE(m.pickTrack(tracks, m.recall(ep).value("sub").toMap()), -1);
        // audio is never off: an empty track is ignored
        m.remember(ep, "audio", QVariant());
        QVERIFY(!m.recall(ep).contains("audio"));
    }

    void pickSameLanguageAndTitle()
    {
        const QVariantList subs{track(1, "chi", "繁體中文"), track(2, "chi", "简体中文"), track(3, "", "简体 (外挂)", true),
                                track(4, "", "繁体 (外挂)", true)};
        // remembered the embedded 简体: the embedded one, not the external one of the same language
        QCOMPARE(mitemite::pickTrack(subs, mitemite::trackPref(track(9, "chi", "简体中文"))), 2);
        // remembered the external 简体: the external one
        QCOMPARE(mitemite::pickTrack(subs, mitemite::trackPref(track(9, "", "简体 (外挂)", true))), 3);
        // next episode only has traditional: nothing fits, mpv's pick stays
        const QVariantList tcOnly{track(1, "chi", "繁體中文")};
        QCOMPARE(mitemite::pickTrack(tcOnly, mitemite::trackPref(track(9, "chi", "简体中文"))), 0);
        // the same language under another title still counts
        const QVariantList renamed{track(1, "jpn", "Japanese 2.0"), track(2, "chi", "国语")};
        QCOMPARE(mitemite::pickTrack(renamed, mitemite::trackPref(track(9, "jpn", "日语 5.1"))), 1);
        // an external track is known by its language, not its file name, which changes every episode
        const QVariantList ep2{track(1, "chi", "简体中文"), track(2, "", "[简体] Show - 02.sc.ass", true)};
        QCOMPARE(mitemite::pickTrack(ep2, mitemite::trackPref(track(9, "", "[简体] Show - 01.sc.ass", true))), 2);
        // an untagged external file: the episode's external track
        const QVariantList plain{track(1, "chi", "简体中文"), track(2, "", "Show - 02.ass", true)};
        QCOMPARE(mitemite::pickTrack(plain, mitemite::trackPref(track(9, "", "Show - 01.ass", true))), 2);
        // langCode, when the entry has it, wins over the shown name
        QVariantMap coded = track(1, "中文", "国语");
        coded.insert("langCode", "zh");
        QCOMPARE(mitemite::trackPref(coded).lang, QStringLiteral("zh"));
        // no language at all: the title decides
        const QVariantList untagged{track(1, "", "Commentary"), track(2, "", "Main")};
        QCOMPARE(mitemite::pickTrack(untagged, mitemite::trackPref(track(9, "", "Main"))), 2);
        QCOMPARE(mitemite::pickTrack(untagged, mitemite::trackPref(track(9, "", "Other"))), 0);
    }

    void unchangedValueDoesNotRewrite()
    {
        QTemporaryDir tmp;
        SeriesMemory m(nullptr, tmp.path());
        const QString ep = tmp.filePath("S/ep1.mkv");
        m.remember(ep, "volume", 70.0);
        const QDateTime written = QFileInfo(m.filePath()).lastModified();
        QTest::qWait(20);
        m.remember(tmp.filePath("S/ep2.mkv"), "volume", 70.0);
        QCOMPARE(QFileInfo(m.filePath()).lastModified(), written);
    }

    void forgetAll()
    {
        QTemporaryDir tmp;
        SeriesMemory m(nullptr, tmp.path());
        m.remember(tmp.filePath("A/1.mkv"), "speed", 2.0);
        m.remember(tmp.filePath("B/1.mkv"), "speed", 2.0);
        QCOMPARE(m.forgetAll(), 2);
        QVERIFY(m.recall(tmp.filePath("A/1.mkv")).isEmpty());
        QCOMPARE(m.forgetAll(), 0);
    }

    void oldestSeriesGoPastTheCap()
    {
        QTemporaryDir tmp;
        SeriesMemory m(nullptr, tmp.path());
        for (int i = 0; i <= SeriesMemory::kMaxSeries; ++i)
            m.remember(tmp.filePath(QStringLiteral("s%1/e.mkv").arg(i)), "speed", 1.0 + i / 1000.0);
        QVERIFY(m.recall(tmp.filePath("s0/e.mkv")).isEmpty());
        QVERIFY(!m.recall(tmp.filePath(QStringLiteral("s%1/e.mkv").arg(SeriesMemory::kMaxSeries))).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstSeriesMemory)
#include "tst_seriesmemory.moc"
