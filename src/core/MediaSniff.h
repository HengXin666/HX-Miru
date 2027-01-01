// Whether a video file starts like its container: a cheap look at the first bytes, so a file that cannot play (a
// renamed text file, a download without its header) stays out of the episode list before anyone opens it
#pragma once

#include <QString>

namespace mitemite {

// False when the suffix names a container with a fixed signature (Matroska/WebM, MP4/MOV, AVI, FLV, ASF, MPEG-TS)
// and the file does not start with it, or the file is empty or unreadable; true for every other suffix
bool containerMatches(const QString &path);

} // namespace mitemite
