#include "VisibleCrop.h"

#include <algorithm>
#include <cmath>

namespace mitemite::video {
namespace {

// One axis of mpv's src_dst_split_scaling (aspect.c) with align 0 (centred), panscan 0, no margins
void splitAxis(double srcSize, double viewSize, double scaled, double zoom, double pan, double &src0, double &src1,
               double &dst0, double &dst1)
{
    scaled *= std::exp2(zoom);
    dst0 = (viewSize - scaled) / 2 + pan * scaled;
    dst1 = dst0 + scaled;
    src0 = 0;
    src1 = srcSize;
    if (dst0 < 0) {
        src0 += -dst0 * srcSize / scaled;
        dst0 = 0;
    }
    if (dst1 > viewSize) {
        src1 -= (dst1 - viewSize) * srcSize / scaled;
        dst1 = viewSize;
    }
}

} // namespace

ViewRects visibleRects(QSize frame, QSizeF display, QSizeF view, ZoomPan zp)
{
    const QSizeF fit = fitted(display, view);
    if (frame.isEmpty() || fit.isEmpty())
        return {};
    double sx0, sx1, dx0, dx1, sy0, sy1, dy0, dy1;
    splitAxis(frame.width(), view.width(), fit.width(), zp.zoom, zp.panX, sx0, sx1, dx0, dx1);
    splitAxis(frame.height(), view.height(), fit.height(), zp.zoom, zp.panY, sy0, sy1, dy0, dy1);
    ViewRects r;
    r.source = QRectF(QPointF(sx0, sy0), QPointF(sx1, sy1));
    r.target = QRectF(QPointF(dx0, dy0), QPointF(dx1, dy1));
    r.scale = fit.width() / display.width() * std::exp2(zp.zoom);
    return r;
}

} // namespace mitemite::video

namespace mitemite::crop {

QRect bake(QRectF visible, QSize frame, double margin, QRect previous)
{
    if (visible.isEmpty() || frame.isEmpty())
        return {};
    const QRectF in = visible.intersected(QRectF(QPointF(0, 0), QSizeF(frame)));
    if (in.isEmpty())
        return {};
    const double aspect = double(frame.width()) / frame.height();
    double w = in.width() * (1 + 2 * margin), h = in.height() * (1 + 2 * margin);
    if (w / h < aspect)
        w = h * aspect;
    int cw = int(std::ceil(w / 2)) * 2;
    if (cw >= kWholeFrame * frame.width())
        return {};
    int ch = std::min(frame.height(), int(std::lround(cw / aspect)));
    if (ch < std::ceil(in.height())) { // rounding: keep the visible rows
        ch = int(std::ceil(in.height()));
        cw = std::min(frame.width(), int(std::ceil(ch * aspect / 2)) * 2);
    }
    QPointF centre = in.center();
    if (!previous.isEmpty()) {
        // a pan leaves the old crop with the view's centre about a margin past the crop's; a zoom barely moves it
        const QPointF moved = in.center() - QRectF(previous).center();
        const double lead = kLead * margin;
        if (std::abs(moved.x()) > lead * in.width())
            centre.rx() += std::copysign(lead * in.width(), moved.x());
        if (std::abs(moved.y()) > lead * in.height())
            centre.ry() += std::copysign(lead * in.height(), moved.y());
    }
    const int x = std::clamp(int(std::lround(centre.x() - cw / 2.0)), 0, frame.width() - cw);
    const int y = std::clamp(int(std::lround(centre.y() - ch / 2.0)), 0, frame.height() - ch);
    return QRect(x, y, cw, ch);
}

bool serves(QRect crop, QRectF visible, QSize frame)
{
    const QRect want = bake(visible, frame, 0);
    if (crop.isEmpty() || want.isEmpty())
        return crop.isEmpty() == want.isEmpty();
    const QRectF in = visible.intersected(QRectF(QPointF(0, 0), QSizeF(frame)));
    if (!QRectF(crop).contains(in))
        return false;
    // a pan margin makes the crop (1 + 2 * margin)^2 of what the view needs; past twice that, zoom moved on
    const double grown = (1 + 2 * kPanMargin) * (1 + 2 * kPanMargin);
    return double(crop.width()) * crop.height() <= 2 * grown * want.width() * want.height();
}

video::ZoomPan compensate(video::ZoomPan view, QRect crop, QSize frame)
{
    if (crop.isEmpty() || frame.isEmpty())
        return view;
    // x' = (x - crop.x) * k maps the frame onto the "frame" mpv sees; its picture is k times larger, so mpv zooms
    // log2(k) less, and the pan (a fraction of the scaled picture) moves by where the crop sits
    const double kx = double(frame.width()) / crop.width(), ky = double(frame.height()) / crop.height();
    video::ZoomPan out;
    out.zoom = view.zoom - std::log2(kx);
    out.panX = (1 - kx) / 2 + view.panX * kx + crop.x() * kx / frame.width();
    out.panY = (1 - ky) / 2 + view.panY * ky + crop.y() * ky / frame.height();
    return out;
}

double splitInTexture(double viewX, const video::ViewRects &view, QRect crop, QSize frame)
{
    if (view.isEmpty() || frame.isEmpty())
        return 0.5;
    const double t = (viewX - view.target.left()) / view.target.width();
    const double sourceX = view.source.left() + t * view.source.width();
    const double x0 = crop.isEmpty() ? 0 : crop.left();
    const double w = crop.isEmpty() ? frame.width() : crop.width();
    return std::clamp((sourceX - x0) / w, 0.0, 1.0);
}

} // namespace mitemite::crop
