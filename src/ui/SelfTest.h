// hx-miru --self-test [file...]: checks the libraries the app needs without opening a window, for the AppImage smoke test
#pragma once

#include <QStringList>

namespace miru {

// Compiles the QML of HxMiru.App, decodes each image with libvips and loads each video in a headless mpv
// (vo=null, ao=null); prints one line per check and returns 0 when all pass. Needs QGuiApplication, hxui::init
// and registerQmlTypes first
int runSelfTest(const QStringList &files);

} // namespace miru
