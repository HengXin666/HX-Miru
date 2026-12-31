// Where HX-MiteMite keeps its mpv state and config, and the mpv.conf reader for its own extra options file
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <utility>

namespace mitemite {

// $XDG_CONFIG_HOME/hx-mitemite, else ~/.config/hx-mitemite
QString mitemiteConfigDir();

// mpv.conf lines as option / value pairs: '#' comments and blank lines skipped, a leading "--" dropped, a bare
// option is "yes", surrounding quotes stripped from the value
QList<std::pair<QByteArray, QByteArray>> parseMpvConf(const QString &text);

// $XDG_STATE_HOME/hx-mitemite, else ~/.local/state/hx-mitemite
QString mitemiteStateDir();

} // namespace mitemite
