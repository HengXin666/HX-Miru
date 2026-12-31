// Player geometry as pure functions: the window size that fits a video, and mpv's video-zoom / video-pan-x/y
// for zooming at the cursor and dragging, so the rules are tested without a window or a decoder
#pragma once

#include <QPointF>
#include <QSize>
#include <QSizeF>

namespace mitemite::video {

// Content size for a video of display size `video`: 100% when it fits in `fraction` of `available`, else scaled
// down with its aspect. A video smaller than `minimum` on both edges is scaled up until both edges reach it,
// then capped by the available area again. Invalid when either size is empty
QSize fitWindow(QSize video, QSize available, double fraction = 0.9, QSize minimum = QSize(480, 270));

// mpv's view of a zoomed video: zoom is video-zoom (log2 of the scale over the letterboxed fit), pan is
// video-pan-x / video-pan-y (fractions of the scaled video's size; positive moves the picture right / down)
struct ZoomPan
{
    double zoom = 0;
    double panX = 0;
    double panY = 0;
    bool operator==(const ZoomPan &) const = default;
};

constexpr double kMaxZoom = 3; // 8x

// Size of the letterboxed video in a view at zoom 0
QSizeF fitted(QSizeF video, QSizeF view);
// Keeps the picture covering the view where it is larger than the view, centred where it is smaller
ZoomPan clamp(ZoomPan s, QSizeF video, QSizeF view);
// Changes the zoom by deltaZoom (log2) keeping the picture point under `cursor` (view coordinates) in place;
// the zoom stays within [0, kMaxZoom], and back at 0 the picture is centred
ZoomPan zoomAt(ZoomPan s, double deltaZoom, QPointF cursor, QSizeF video, QSizeF view);
// Moves the picture by `delta` view pixels (a drag), clamped
ZoomPan panBy(ZoomPan s, QPointF delta, QSizeF video, QSizeF view);

} // namespace mitemite::video
