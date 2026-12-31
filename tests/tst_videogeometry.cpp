// Player geometry: window fit to the video within the screen, zoom at the cursor, pan limits
#include "VideoGeometry.h"

#include <QtTest>

using namespace mitemite::video;

class TstVideoGeometry : public QObject
{
    Q_OBJECT

private slots:
    void fitWindowKeepsSizeWhenItFits()
    {
        QCOMPARE(fitWindow({1280, 720}, {2560, 1400}), QSize(1280, 720));
    }
    void fitWindowScalesDownWithAspect()
    {
        // 4K on a 1080p screen: 90% of the available height bounds it
        const QSize s = fitWindow({3840, 2160}, {1920, 1040});
        QCOMPARE(s, QSize(1664, 936));
        QVERIFY(std::abs(double(s.width()) / s.height() - 16.0 / 9.0) < 0.01);
        // a tall phone video is bound by the height
        QCOMPARE(fitWindow({1080, 1920}, {1920, 1040}), QSize(527, 936));
    }
    void fitWindowGrowsTinyVideos()
    {
        QCOMPARE(fitWindow({320, 240}, {1920, 1040}), QSize(480, 360));
        // but never past the available area
        QCOMPARE(fitWindow({100, 20}, {600, 400}), QSize(540, 108));
    }
    void fitWindowRejectsEmpty()
    {
        QVERIFY(!fitWindow({}, {1920, 1080}).isValid());
        QVERIFY(!fitWindow({1920, 1080}, {}).isValid());
    }

    void zoomAtCentreHasNoPan()
    {
        const ZoomPan z = zoomAt({}, 1, {640, 360}, {1920, 1080}, {1280, 720});
        QCOMPARE(z.zoom, 1.0);
        QCOMPARE(z.panX, 0.0);
        QCOMPARE(z.panY, 0.0);
    }
    void zoomAtKeepsThePointUnderTheCursor()
    {
        const QSizeF video(1920, 1080), view(1280, 720);
        const QPointF cursor(1000, 200);
        const ZoomPan z = zoomAt({}, 1, cursor, video, view);
        // the picture point at the cursor before (zoom 0, no pan) is still under the cursor after
        const QSizeF before = fitted(video, view), after = before * 2;
        const double ux = (cursor.x() - view.width() / 2) / before.width();
        const double x = view.width() / 2 + z.panX * after.width() + ux * after.width();
        QVERIFY(std::abs(x - cursor.x()) < 1e-6);
        const double uy = (cursor.y() - view.height() / 2) / before.height();
        const double y = view.height() / 2 + z.panY * after.height() + uy * after.height();
        QVERIFY(std::abs(y - cursor.y()) < 1e-6);
    }
    void zoomAtCornerIsClampedToTheEdge()
    {
        // a cursor in the letterbox bar of a 4:3 video cannot pull the picture off the view
        const QSizeF video(640, 480), view(1280, 720);
        const ZoomPan z = zoomAt({}, 0.5, {0, 360}, video, view);
        const QSizeF scaled = fitted(video, view) * std::exp2(z.zoom); // 960 x 720 * 1.41: 1358 wide
        QVERIFY(scaled.width() > view.width());
        QCOMPARE(z.panX, (scaled.width() - view.width()) / (2 * scaled.width()));
    }
    void zoomBackToZeroCentres()
    {
        ZoomPan z = zoomAt({}, 1, {100, 100}, {1920, 1080}, {1280, 720});
        QVERIFY(z.panX != 0);
        z = zoomAt(z, -1, {900, 600}, {1920, 1080}, {1280, 720});
        QCOMPARE(z, ZoomPan{});
        // and never below the fit
        QCOMPARE(zoomAt({}, -1, {100, 100}, {1920, 1080}, {1280, 720}), ZoomPan{});
        QCOMPARE(zoomAt({}, 10, {640, 360}, {1920, 1080}, {1280, 720}).zoom, kMaxZoom);
    }
    void panByStopsAtTheEdges()
    {
        const QSizeF video(1920, 1080), view(1280, 720);
        const ZoomPan z{1, 0, 0};
        const ZoomPan moved = panBy(z, {100, 0}, video, view);
        QCOMPARE(moved.panX, 100.0 / 2560);
        const ZoomPan far = panBy(z, {5000, -5000}, video, view);
        QCOMPARE(far.panX, 0.25);  // (2560 - 1280) / (2 * 2560)
        QCOMPARE(far.panY, -0.25); // (1440 - 720) / (2 * 1440)
        // not zoomed: nothing to pan
        QCOMPARE(panBy({}, {100, 100}, video, view), ZoomPan{});
    }
};

QTEST_GUILESS_MAIN(TstVideoGeometry)
#include "tst_videogeometry.moc"
