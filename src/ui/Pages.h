// The window's pages from C++ (benches, shooter): Main.qml's `pages` (qml/Pages.qml) by key, null while the PageHost
// has not made that page yet. Nothing here reaches a page by its QML id
#pragma once

#include <QObject>
#include <QVariant>

namespace mitemite {

inline QObject *pageOf(const QObject *window, const char *key)
{
    auto *pages = window->property("pages").value<QObject *>();
    return pages ? pages->property(key).value<QObject *>() : nullptr;
}

} // namespace mitemite
