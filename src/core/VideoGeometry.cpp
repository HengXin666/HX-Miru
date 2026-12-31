#include "VideoGeometry.h"

#include <algorithm>
#include <cmath>

namespace mitemite::video {

QSize fitWindow(QSize video, QSize available, double fraction, QSize minimum)
{
    if (video.isEmpty() || available.isEmpty())
        return {};
    const double w = video.width(), h = video.height();
    const double maxW = available.width() * fraction, maxH = available.height() * fraction;
    double scale = 1;
    if (w < minimum.width() && h < minimum.height())
        scale = std::max(minimum.width() / w, minimum.height() / h);
    scale = std::min({scale, maxW / w, maxH / h});
    return QSize(std::max(1, int(std::lround(w * scale))), std::max(1, int(std::lround(h * scale))));
}

QSizeF fitted(QSizeF video, QSizeF view)
{
    if (video.isEmpty() || view.isEmpty())
        return {};
    const double s = std::min(view.width() / video.width(), view.height() / video.height());
    return video * s;
}

namespace {

// Pan limit on one axis: half the overhang, as a fraction of the scaled size; 0 when the picture fits
double panLimit(double scaled, double view)
{
    return scaled > view ? (scaled - view) / (2 * scaled) : 0;
}

} // namespace

ZoomPan clamp(ZoomPan s, QSizeF video, QSizeF view)
{
    s.zoom = std::clamp(s.zoom, 0.0, kMaxZoom);
    const QSizeF scaled = fitted(video, view) * std::exp2(s.zoom);
    if (scaled.isEmpty())
        return {};
    const double lx = panLimit(scaled.width(), view.width()), ly = panLimit(scaled.height(), view.height());
    s.panX = std::clamp(s.panX, -lx, lx);
    s.panY = std::clamp(s.panY, -ly, ly);
    return s;
}

ZoomPan zoomAt(ZoomPan s, double deltaZoom, QPointF cursor, QSizeF video, QSizeF view)
{
    const QSizeF base = fitted(video, view);
    if (base.isEmpty())
        return {};
    ZoomPan out = s;
    out.zoom = std::clamp(s.zoom + deltaZoom, 0.0, kMaxZoom);
    if (std::abs(out.zoom) < 1e-3)
        return {};
    const QSizeF before = base * std::exp2(s.zoom), after = base * std::exp2(out.zoom);
    // cursor relative to the view centre; u is the picture point under it, in fractions of the picture
    const double dx = cursor.x() - view.width() / 2, dy = cursor.y() - view.height() / 2;
    const double ux = (dx - s.panX * before.width()) / before.width();
    const double uy = (dy - s.panY * before.height()) / before.height();
    out.panX = dx / after.width() - ux;
    out.panY = dy / after.height() - uy;
    return clamp(out, video, view);
}

ZoomPan panBy(ZoomPan s, QPointF delta, QSizeF video, QSizeF view)
{
    const QSizeF scaled = fitted(video, view) * std::exp2(s.zoom);
    if (scaled.isEmpty())
        return s;
    s.panX += delta.x() / scaled.width();
    s.panY += delta.y() / scaled.height();
    return clamp(s, video, view);
}

} // namespace mitemite::video
