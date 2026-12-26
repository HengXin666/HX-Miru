// libvips pulls in GLib, whose "signals" field clashes with Qt's signals macro
#pragma once

#pragma push_macro("signals")
#undef signals
#include <vips/vips.h>
#pragma pop_macro("signals")
