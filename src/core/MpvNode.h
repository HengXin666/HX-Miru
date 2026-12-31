// mpv_node to QVariant, and a guard that frees an mpv-allocated node
#pragma once

#include <QVariant>

#include <mpv/client.h>

namespace mitemite {

QVariant nodeToVariant(const mpv_node *node);

struct NodeGuard
{
    mpv_node node{};
    ~NodeGuard() { mpv_free_node_contents(&node); }
};

// Raw "screenshot-raw" result (w, h, stride, format, data) to a QImage copy
QImage screenshotNodeToImage(const mpv_node *node);

} // namespace mitemite
