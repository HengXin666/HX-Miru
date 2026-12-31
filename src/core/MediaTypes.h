// Tells images and videos apart by suffix, with a content sniff for unknown suffixes
#pragma once

#include <QString>

namespace mitemite {

enum class MediaKind { Other, Image, Video };

// Suffix only; cheap enough for the GUI thread
MediaKind kindBySuffix(const QString &fileName);

// Suffix first, then QMimeDatabase content sniff for files the suffix does not decide; reads the file
MediaKind kindOf(const QString &path);

// GIF, WebP, APNG and friends that may hold more than one frame
bool mayBeAnimated(const QString &fileName);

// Subtitle files mpv can load as external tracks
bool isSubtitleFile(const QString &fileName);

} // namespace mitemite
