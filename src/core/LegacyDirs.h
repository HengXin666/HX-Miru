// Moves what the app kept under its earlier name HX-Miru into the HX-MiteMite XDG directories
#pragma once

#include <QString>

namespace mitemite {

// Moves from into to: a plain rename when to is missing, else entry by entry, an entry whose name to already holds
// landing as <name>.old (then .old.1, .old.2 ...); from is removed once empty. Idempotent; returns entries moved
int mergeDirInto(const QString &from, const QString &to);

// $XDG_CONFIG_HOME/hx-miru and $XDG_STATE_HOME/hx-miru into mitemiteConfigDir() and mitemiteStateDir(), then
// hx-miru.ini renamed to hx-mitemite.ini (kept as hx-mitemite.ini.old when both exist); mpv's old watch_later removed
void migrateLegacyDirs();

} // namespace mitemite
