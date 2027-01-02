// What part of the frame a zoomed player shows, as mpv's vo_gpu computes it (video/out/aspect.c), and the crop the
// enhancement shaders run on: Anime4K then works on the visible part only, at its real magnification, instead of
// the whole frame (mpv's video-zoom / video-pan / video-crop only move the final scaler's source rectangle)
#pragma once

#include "VideoGeometry.h"

#include <QRect>
#include <QRectF>
#include <QSize>
#include <QSizeF>

namespace mitemite::video {

struct ViewRects
{
    QRectF source; // the visible part of the frame, in decoded (storage) pixels
    QRectF target; // where it lands in the view, view pixels
    double scale = 0; // view pixels per display pixel of the video; 0 when a size is unknown
    bool isEmpty() const { return source.isEmpty() || target.isEmpty(); }
};

// frame: decoded size (video-params w x h); display: dwidth x dheight (differs for anamorphic video); view: the
// player in device pixels
ViewRects visibleRects(QSize frame, QSizeF display, QSizeF view, ZoomPan zp);

} // namespace mitemite::video

namespace mitemite::crop {

// At or above this share of the frame's width the shaders get the whole frame
inline constexpr double kWholeFrame = 0.9;
// A crop grown by this share of its size on each side, so pans move mpv's zoom alone until they leave it (each new
// crop rebuilds mpv's hook chain); the shaders size themselves by the visible part, so the margin costs GPU time only
inline constexpr double kPanMargin = 0.25;

// The rectangle the crop shader keeps (decoded pixels): `visible` grown by margin of its size on each side, then
// to the frame's own aspect (mpv sizes the cropped texture as the whole frame scaled down, the same on both axes),
// kept in the frame. Empty when that would be (nearly) the whole frame: then nothing is cropped. previous is the
// crop the view just left: on an axis where the view went past it, the new crop sits kLead of the margin further
// that way, so a drag that goes on crosses fewer crops (each one rebuilds mpv's hook chain)
QRect bake(QRectF visible, QSize frame, double margin, QRect previous = {});
// Share of the margin moved ahead of a pan: ahead 1 + kLead, behind 1 - kLead of it, the same size
inline constexpr double kLead = 0.5;
// A crop still serves while it holds the visible part and is not much larger than the visible part needs
// (zoomed further in, the shaders would work mostly off screen)
bool serves(QRect crop, QRectF visible, QSize frame);
// mpv's zoom and pan once the crop shader runs: mpv then takes the crop for the whole frame, so the same picture
// needs less zoom and a pan measured in the crop. The view shows exactly what `view` shows without a crop
video::ZoomPan compensate(video::ZoomPan view, QRect crop, QSize frame);
// The split line at view x as a fraction across the texture the shaders see (the crop, or the whole frame when
// crop is empty), clamped to [0, 1]
double splitInTexture(double viewX, const video::ViewRects &view, QRect crop, QSize frame);

} // namespace mitemite::crop
