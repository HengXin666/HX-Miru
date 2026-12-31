// One video frame through a private headless libmpv; blocking, for worker threads
#pragma once

#include <QImage>
#include <QString>

namespace mitemite::MpvFrameGrab {

// Frame at seconds into the file
QImage grabAt(const QString &path, double seconds, QString *error = nullptr, int timeoutMs = 15000);
// Frame at fraction (0..1) of the duration
QImage grabAtFraction(const QString &path, double fraction, QString *error = nullptr, int timeoutMs = 15000);

} // namespace mitemite::MpvFrameGrab
