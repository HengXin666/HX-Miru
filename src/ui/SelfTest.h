// hx-mitemite --self-test [file...]: checks the libraries the app needs without opening a window, for the AppImage smoke test
#pragma once

#include <QStringList>

namespace mitemite {

// Compiles the QML of HxMiteMite.App, checks that its compiled AppActions follow Actions (keys, rebinding,
// 设置 → 快捷键) and that the effect rows follow saved changes, decodes each image with libvips and loads each
// video in a headless mpv (vo=null, ao=null); prints one line per check and returns 0 when all pass. Needs
// QGuiApplication, hxui::init and registerQmlTypes first
int runSelfTest(const QStringList &files);

} // namespace mitemite
