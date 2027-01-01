// Why a file did not play, in words for the player: a Chinese title and hint for the common cases, mpv's own text as
// the detail. Decided by mpv's error code and the last error it logged for the file, never by searching the text
#pragma once

#include <QString>
#include <QVariantMap>

namespace mitemite {

struct PlaybackError
{
    QString title;  // empty: no error
    QString hint;   // what it likely means, what to try
    QString detail; // mpv's error string, and its last error log line when there was one
    bool isEmpty() const { return title.isEmpty(); }
    QVariantMap toMap() const; // {title, hint, detail}, empty when there is no error
};

// mpvError: the mpv_error of the end-file event; log: the last error-level log line for this file ("" when none)
PlaybackError describePlaybackError(int mpvError, const QString &log);

} // namespace mitemite
