// 画质横幅: what mpv reports about a file, mapped to the words the banner shows
#include "PlaybackBadges.h"

#include <QtTest>

using namespace mitemite::badges;

Q_DECLARE_METATYPE(mitemite::badges::Signal)

class TestBadges : public QObject
{
    Q_OBJECT

private slots:
    void mapping_data();
    void mapping();
    void nothingBeforeDecode();
    void plainFileStaysQuiet();
    void variantForQml();
};

namespace {

Signal sig(QSize size, double fps, const QString &gamma = QStringLiteral("bt.1886"),
           const QString &primaries = QStringLiteral("bt.709"))
{
    Signal s;
    s.size = size;
    s.fps = fps;
    s.gamma = gamma;
    s.primaries = primaries;
    return s;
}

const QSize k1080{1920, 1080};
const QSize k4k{3840, 2160};

} // namespace

void TestBadges::mapping_data()
{
    QTest::addColumn<Signal>("signal");
    QTest::addColumn<QString>("tier");
    QTest::addColumn<QString>("headline");
    QTest::addColumn<QStringList>("tags");
    QTest::addColumn<QString>("note");

    Signal dv = sig(k4k, 23.976, "pq", "bt.2020");
    dv.dolbyVisionProfile = 8;
    dv.targetGamma = "bt.1886";
    QTest::newRow("dolby vision 8.1, tone mapped")
        << dv << "dolby" << "杜比视界 · HDR10" << QStringList{"4K"} << "按 HDR10 基础层呈现 · 已映射为 SDR 显示";

    Signal p5 = sig(k4k, 59.94, "pq", "bt.2020");
    p5.dolbyVisionProfile = 5;
    QTest::newRow("dolby vision 5, no base layer")
        << p5 << "dolby" << "杜比视界" << QStringList{"4K", "60 帧"} << "P5 无兼容基础层, 色彩可能失真";

    Signal dvHlg = sig(k1080, 50, "hlg", "bt.2020");
    dvHlg.dolbyVisionProfile = 8;
    QTest::newRow("dolby vision 8.4 over HLG")
        << dvHlg << "dolby" << "杜比视界 · HLG" << QStringList{"50 帧"} << "按 HLG 基础层呈现";

    Signal hdr = sig(k4k, 59.94, "pq", "bt.2020");
    hdr.targetGamma = "pq";
    QTest::newRow("HDR10 passed through") << hdr << "hdr" << "HDR10" << QStringList{"4K", "60 帧"} << "";

    QTest::newRow("HLG 1080p25") << sig(k1080, 25, "hlg", "bt.2020") << "hdr" << "HLG" << QStringList{} << "";

    Signal interp = sig(k4k, 29.97);
    interp.interpMultiplier = 2;
    QTest::newRow("4K, 补帧 to 60") << interp << "uhd" << "4K 60 帧 · 补帧已开启" << QStringList{} << "";

    Signal anime = sig(k1080, 23.976);
    anime.interpMultiplier = 2;
    anime.enhanceOn = true;
    QTest::newRow("1080p anime, 补帧 and 增强")
        << anime << "motion" << "48 帧 · 补帧已开启" << QStringList{"画质增强"} << "";

    QTest::newRow("4K 24") << sig(k4k, 24) << "uhd" << "4K" << QStringList{} << "";
    QTest::newRow("scope crop is 4K") << sig({3840, 1600}, 24) << "uhd" << "4K" << QStringList{} << "";
    QTest::newRow("8K 60") << sig({7680, 4320}, 60) << "uhd" << "8K 60 帧" << QStringList{} << "";
    QTest::newRow("1080p 120") << sig(k1080, 119.88) << "motion" << "120 帧" << QStringList{} << "";

    Signal surround = sig(k1080, 23.976);
    surround.surroundOn = true;
    surround.audioChannels = 6;
    QTest::newRow("5.1 with 环绕") << surround << "feature" << "5.1 环绕声" << QStringList{} << "";

    Signal both = sig(k1080, 24);
    both.enhanceOn = true;
    both.audioChannels = 8;
    QTest::newRow("增强 and 7.1 source") << both << "feature" << "画质增强 · 7.1 声道" << QStringList{} << "";

    QTest::newRow("SDR wide gamut") << sig(k1080, 24, "bt.1886", "bt.2020") << "feature" << "BT.2020 广色域"
                                    << QStringList{} << "";

    Signal hdrAll = sig(k4k, 59.94, "pq", "bt.2020");
    hdrAll.targetGamma = "srgb";
    hdrAll.enhanceOn = true;
    hdrAll.surroundOn = true;
    QTest::newRow("HDR with every extra") << hdrAll << "hdr" << "HDR10"
                                          << QStringList{"4K", "60 帧", "画质增强", "环绕声"} << "已映射为 SDR 显示";
}

void TestBadges::mapping()
{
    QFETCH(Signal, signal);
    QFETCH(QString, tier);
    QFETCH(QString, headline);
    QFETCH(QStringList, tags);
    QFETCH(QString, note);
    const Banner b = compute(signal);
    QCOMPARE(tierName(b.tier), tier);
    QCOMPARE(b.headline, headline);
    QCOMPARE(b.tags, tags);
    QCOMPARE(b.note, note);
}

void TestBadges::nothingBeforeDecode()
{
    QVERIFY(compute(Signal{}).isEmpty());
    QVERIFY(compute(Signal{}).toVariant().isEmpty());
}

void TestBadges::plainFileStaysQuiet()
{
    QVERIFY(compute(sig(k1080, 23.976)).isEmpty());
    QVERIFY(compute(sig({1280, 720}, 30)).isEmpty());
    // 47.5 is the line: 46 帧 is not high frame rate
    QVERIFY(compute(sig(k1080, 46)).isEmpty());
}

void TestBadges::variantForQml()
{
    Signal s = sig(k4k, 59.94, "pq", "bt.2020");
    s.targetGamma = "bt.1886";
    const QVariantMap m = compute(s).toVariant();
    QCOMPARE(m.value("tier").toString(), "hdr");
    QCOMPARE(m.value("headline").toString(), "HDR10");
    QCOMPARE(m.value("tags").toStringList(), (QStringList{"4K", "60 帧"}));
    QCOMPARE(m.value("note").toString(), "已映射为 SDR 显示");
}

QTEST_GUILESS_MAIN(TestBadges)
#include "tst_badges.moc"
