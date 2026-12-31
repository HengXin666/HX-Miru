// Decodes images with libvips (shrink on load, EXIF rotation, ICC to sRGB), QImageReader as fallback
#pragma once

#include <QImage>
#include <QRect>
#include <QSize>
#include <QString>

namespace mitemite {

struct DecodeResult
{
    QImage image;     // RGBA8888 or RGBX8888, sRGB, already rotated
    QSize sourceSize; // full image size after EXIF rotation
    double ms = 0;    // wall time of the decode
    bool animated = false;
    bool full = false; // decoded at native size, so no larger version exists
    bool viaVips = false;
    QString error;
};

struct ProbeInfo
{
    QSize size; // after EXIF rotation
    int pages = 1;
    bool ok = false;
};

namespace decoder {

// Starts libvips once and bounds its operation cache; safe to call from any thread
void init();

// Header only: size after rotation and frame count
ProbeInfo probe(const QString &path);

// Fits the image into target (device pixels) without upscaling; an invalid target decodes full size
DecodeResult decodeFit(const QString &path, const QSize &target);

// Pixels of rect at a pyramid level: level 0 is native size, level n is native / 2^n. rect is in that
// level's rotated coordinates and is clipped to the image
QImage decodeRegion(const QString &path, int level, const QRect &rect, QString *error = nullptr);

// Size of the image at a level, rotated
QSize levelSize(const QSize &sourceSize, int level);

// Drops the opened images kept for region decoding
void releaseRegionSources();

// libvips version and which of its optional loaders (HEIF, JPEG XL, SVG, ...) it found
QString backendInfo();

} // namespace decoder
} // namespace mitemite
