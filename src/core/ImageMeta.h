// Header-only reads for the viewer: the embedded EXIF thumbnail and a few EXIF fields
#pragma once

#include <QImage>
#include <QString>
#include <QVariantMap>

namespace mitemite::decoder {

// The JPEG thumbnail libvips finds in the EXIF block, turned upright; null when there is none
QImage exifThumbnail(const QString &path);
bool hasExifThumbnail(const QString &path);

// {width, height, format, camera, lens, exposure, aperture, iso, focal, taken, software}; absent keys are unknown
QVariantMap metadata(const QString &path);

} // namespace mitemite::decoder
