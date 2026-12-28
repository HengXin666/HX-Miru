// Where HX-Miru keeps its mpv state and config, and the mpv.conf reader for its own extra options file
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <utility>

namespace miru {

// $XDG_CONFIG_HOME/hx-miru, else ~/.config/hx-miru
QString miruConfigDir();

// mpv.conf lines as option / value pairs: '#' comments and blank lines skipped, a leading "--" dropped, a bare
// option is "yes", surrounding quotes stripped from the value
QList<std::pair<QByteArray, QByteArray>> parseMpvConf(const QString &text);

// $XDG_STATE_HOME/hx-miru, else ~/.local/state/hx-miru
QString miruStateDir();

} // namespace miru
