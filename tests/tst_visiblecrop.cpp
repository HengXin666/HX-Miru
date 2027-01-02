// The visible part of a zoomed video as mpv computes it, the crop the enhancement shaders get, and where the
// comparison split falls in the texture they see
#include "VisibleCrop.h"

#include <QtTest>

using namespace mitemite;
using namespace mitemite::video;

namespace {

const QSize k1080{1920, 1080};

bool near(const QRectF &a, const QRectF &b, double eps = 0.5)
{
    return std::abs(a.left() - b.left()) < eps && std::abs(a.top() - b.top()) < eps &&
           std::abs(a.right() - b.right()) < eps && std::abs(a.bottom() - b.bottom()) < eps;
}

} // namespace

class TstVisibleCrop : public QObject
{
    Q_OBJECT

private slots:
    void unzoomedShowsTheWholeFrameLetterboxed()
    {
        const ViewRects r = visibleRects(k1080, QSizeF(k1080), {1920, 1200}, {});
        QVERIFY(near(r.source, QRectF(0, 0, 1920, 1080)));
        QVERIFY(near(r.target, QRectF(0, 60, 1920, 1080)));
        QCOMPARE(r.scale, 1.0);
        QVERIFY(crop::bake(r.source, k1080, crop::kPanMargin).isEmpty());
    }
    void zoomTwiceAtTheCentreShowsTheMiddleQuarter()
    {
        const ViewRects r = visibleRects(k1080, QSizeF(k1080), QSizeF(k1080), {1, 0, 0});
        QVERIFY(near(r.source, QRectF(480, 270, 960, 540)));
        QVERIFY(near(r.target, QRectF(0, 0, 1920, 1080)));
        QCOMPARE(r.scale, 2.0);
    }
    void panMovesTheVisiblePart()
    {
        // pan is a fraction of the scaled picture; +0.25 at 2x moves the picture right by a half view
        const ViewRects r = visibleRects(k1080, QSizeF(k1080), QSizeF(k1080), {1, 0.25, 0});
        QVERIFY(near(r.source, QRectF(0, 270, 960, 540)));
    }
    void zoomInsideTheLetterboxCropsOneAxis()
    {
        // 1.25x in a tall view: wider than the view, still shorter than it
        const ViewRects r = visibleRects(k1080, QSizeF(k1080), {1920, 1600}, {std::log2(1.25), 0, 0});
        QVERIFY(near(r.source, QRectF(192, 0, 1536, 1080)));
        QCOMPARE(r.target.height(), 1350.0);
    }
    void anamorphicUsesTheDisplayAspect()
    {
        // DVD: 720x480 stored, shown 854x480
        const ViewRects r = visibleRects({720, 480}, {854, 480}, {1708, 960}, {1, 0, 0});
        QVERIFY(near(r.source, QRectF(180, 120, 360, 240)));
        QCOMPARE(r.scale, 4.0);
    }
    void unknownSizesGiveNothing()
    {
        QVERIFY(visibleRects({}, QSizeF(k1080), QSizeF(k1080), {}).isEmpty());
        QVERIFY(visibleRects(k1080, QSizeF(k1080), {}, {}).isEmpty());
    }

    void bakeGrowsByTheMarginAtTheFramesAspect()
    {
        const QRectF visible(480.5, 270, 960, 540);
        const QRect c = crop::bake(visible, k1080, crop::kPanMargin);
        QCOMPARE(c.size(), QSize(1440, 810)); // a quarter more on each side
        QVERIFY(QRectF(c).contains(visible));
        QVERIFY(std::abs(c.center().x() - 960.5) <= 1 && std::abs(c.center().y() - 540) <= 1);
        // a strip wider than the frame's aspect grows down to it, so mpv scales both axes alike
        const QRect strip = crop::bake(QRectF(100, 500, 1200, 100), k1080, 0);
        QCOMPARE(strip.size(), QSize(1200, 675));
        QVERIFY(QRectF(strip).contains(QRectF(100, 500, 1200, 100)));
        const QRect tall = crop::bake(QRectF(900, 0, 200, 1080), k1080, 0);
        QVERIFY(tall.isEmpty()); // as tall as the frame: the whole frame
    }
    void bakeStaysInTheFrame()
    {
        const QRect c = crop::bake(QRectF(0, 0, 480, 270), k1080, crop::kPanMargin);
        QCOMPARE(c.topLeft(), QPoint(0, 0));
        QCOMPARE(c.size(), QSize(720, 405));
        const QRect br = crop::bake(QRectF(1440, 810, 480, 270), k1080, crop::kPanMargin);
        QCOMPARE(br.bottomRight(), QPoint(1919, 1079));
    }
    void nearlyTheWholeFrameIsNotCropped()
    {
        QVERIFY(crop::bake(QRectF(20, 10, 1880, 1060), k1080, 0).isEmpty());
        QVERIFY(crop::bake(QRectF(192, 0, 1536, 1080), k1080, 0).isEmpty()); // full height needs the full width
        QVERIFY(!crop::bake(QRectF(480, 270, 960, 540), k1080, crop::kPanMargin).isEmpty());
    }
    void servesWhileItHoldsTheVisiblePart()
    {
        const QRectF visible(480, 270, 960, 540);
        const QRect c = crop::bake(visible, k1080, crop::kPanMargin);
        QVERIFY(crop::serves(c, visible, k1080));
        QVERIFY(crop::serves(c, visible.translated(100, 50), k1080)); // a small pan
        QVERIFY(crop::serves(c, visible.translated(200, -100), k1080));
        QVERIFY(!crop::serves(c, visible.translated(300, 0), k1080)); // past the margin
        QVERIFY(!crop::serves(c, QRectF(0, 0, 1920, 1080), k1080));   // zoomed back out
        QVERIFY(!crop::serves(c, QRectF(840, 472, 240, 135), k1080)); // zoomed far in
        QVERIFY(crop::serves({}, QRectF(0, 0, 1920, 1080), k1080));
        QVERIFY(!crop::serves({}, visible, k1080));
    }
    // A crop baked as the view leaves the last one leans the way it went, at the same size; a zoom (the view's
    // centre where the crop's was) keeps it centred
    void rebakeLeansAheadOfThePan()
    {
        const QRectF visible(480, 270, 480, 270);
        const QRect first = crop::bake(visible, k1080, crop::kPanMargin);
        const QRectF right = visible.translated(150, 0); // past the 120 px margin
        QVERIFY(!crop::serves(first, right, k1080));
        const QRect centred = crop::bake(right, k1080, crop::kPanMargin);
        const QRect ahead = crop::bake(right, k1080, crop::kPanMargin, first);
        QCOMPARE(ahead.size(), centred.size());
        QVERIFY(QRectF(ahead).contains(right));
        QCOMPARE(ahead.top(), centred.top());
        QCOMPARE(ahead.x() - centred.x(), int(std::lround(crop::kLead * crop::kPanMargin * right.width())));
        const QRectF zoomed(540, 304, 360, 202);
        QCOMPARE(crop::bake(zoomed, k1080, crop::kPanMargin, first), crop::bake(zoomed, k1080, crop::kPanMargin));
    }
    // A steady drag across the frame, a pixel at a time: leaning ahead needs a third fewer crops, and every crop
    // holds what the view shows
    void steadyDragCrossesFewerCrops()
    {
        const auto drag = [](bool lean) {
            QRectF visible(0, 405, 480, 270);
            QRect c = crop::bake(visible, k1080, crop::kPanMargin);
            int crops = 1;
            for (; visible.right() < k1080.width(); visible.translate(1, 0)) {
                if (crop::serves(c, visible, k1080))
                    continue;
                c = crop::bake(visible, k1080, crop::kPanMargin, lean ? c : QRect());
                ++crops;
                if (!QRectF(c).contains(visible.intersected(QRectF(0, 0, 1920, 1080))))
                    return -1;
            }
            return crops;
        };
        const int centred = drag(false), ahead = drag(true);
        QVERIFY(ahead > 0 && centred > 0);
        QVERIFY2(ahead * 4 <= centred * 3, qPrintable(QStringLiteral("%1 vs %2").arg(ahead).arg(centred)));
    }
    // A drag moves the picture exactly with the cursor: the frame point under the cursor before a move is under the
    // cursor after it, at every zoom, in a view of any shape, and on a HiDPI screen where the pointer moves in
    // logical pixels and mpv draws in device pixels. An axis where the picture fits the view does not move
    void dragMovesThePictureWithTheCursor()
    {
        const auto frameAt = [](const ViewRects &r, QPointF p) {
            return QPointF(r.source.left() + (p.x() - r.target.left()) / r.target.width() * r.source.width(),
                           r.source.top() + (p.y() - r.target.top()) / r.target.height() * r.source.height());
        };
        for (const double dpr : {1.0, 1.25, 2.0})
            for (const QSizeF view : {QSizeF(1280, 720), QSizeF(1000, 800), QSizeF(1600, 600)})
                for (const double zoom : {0.5, 1.0, 2.0, 3.0}) {
                    const ZoomPan start = clamp({zoom, 0, 0}, QSizeF(k1080), view);
                    const QPointF cursor(view.width() * 0.4, view.height() * 0.55), delta(37, -23);
                    const ZoomPan moved = panBy(start, delta, QSizeF(k1080), view);
                    QVERIFY(moved != start);
                    const QSizeF device = view * dpr;
                    const QPointF before = frameAt(visibleRects(k1080, QSizeF(k1080), device, start), cursor * dpr);
                    const QSizeF scaled = fitted(QSizeF(k1080), view) * std::exp2(start.zoom);
                    const QPointF follow(scaled.width() > view.width() ? delta.x() : 0,
                                         scaled.height() > view.height() ? delta.y() : 0);
                    const QPointF after =
                        frameAt(visibleRects(k1080, QSizeF(k1080), device, moved), (cursor + follow) * dpr);
                    QVERIFY2((before - after).manhattanLength() < 1e-6,
                             qPrintable(QString("dpr %1 view %2x%3 zoom %4: %5,%6 -> %7,%8")
                                            .arg(dpr).arg(view.width()).arg(view.height()).arg(zoom)
                                            .arg(before.x()).arg(before.y()).arg(after.x()).arg(after.y())));
                }
    }
    // mpv takes the crop for the whole frame: the compensated zoom and pan show the same part of the picture at the
    // same place in the view, for any crop that holds it
    void compensatedViewShowsTheSamePicture()
    {
        const QSizeF view(1280, 800);
        for (const ZoomPan zp : {ZoomPan{1, 0, 0}, ZoomPan{2, 0.3, -0.2}, ZoomPan{3, -0.43, 0.4}, ZoomPan{1.5, 0.1, 0.05}}) {
            const ZoomPan z = clamp(zp, QSizeF(k1080), view);
            const ViewRects before = visibleRects(k1080, QSizeF(k1080), view, z);
            const QRect c = crop::bake(before.source, k1080, crop::kPanMargin);
            QVERIFY(!c.isEmpty());
            const ViewRects after = visibleRects(k1080, QSizeF(k1080), view, crop::compensate(z, c, k1080));
            const double kx = 1920.0 / c.width(), ky = 1080.0 / c.height();
            const QRectF back(after.source.left() / kx + c.left(), after.source.top() / ky + c.top(),
                              after.source.width() / kx, after.source.height() / ky);
            QVERIFY2(near(back, before.source, 1.0), qPrintable(QString("zoom %1").arg(z.zoom)));
            QVERIFY(near(after.target, before.target, 1.0));
        }
        QCOMPARE(crop::compensate({1, 0.2, 0.1}, {}, k1080), (ZoomPan{1, 0.2, 0.1}));
    }
    void splitMapsTheViewOntoTheTexture()
    {
        const ViewRects whole = visibleRects(k1080, QSizeF(k1080), {1920, 1200}, {});
        QCOMPARE(crop::splitInTexture(960, whole, {}, k1080), 0.5);
        QCOMPARE(crop::splitInTexture(-50, whole, {}, k1080), 0.0);
        const ViewRects zoomed = visibleRects(k1080, QSizeF(k1080), QSizeF(k1080), {1, 0, 0});
        // the view's middle is the frame's middle: half way across the whole frame, and across a centred crop
        QCOMPARE(crop::splitInTexture(960, zoomed, {}, k1080), 0.5);
        QCOMPARE(crop::splitInTexture(960, zoomed, QRect(360, 202, 1200, 675), k1080), 0.5);
        // the view's left edge is the crop's 120th pixel
        QCOMPARE(crop::splitInTexture(0, zoomed, QRect(360, 202, 1200, 675), k1080), 0.1);
    }
};

QTEST_GUILESS_MAIN(TstVisibleCrop)
#include "tst_visiblecrop.moc"
