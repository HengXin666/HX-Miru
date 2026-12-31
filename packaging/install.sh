#!/usr/bin/env bash
# Builds and installs hx-mitemite into ~/.local; --default also makes it the default app for images and videos
# Extra CMake flags go in CMAKE_ARGS, e.g. CMAKE_ARGS=-DHXUI_GIT=<url>
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${BUILD_DIR:-$here/build}"
prefix="${PREFIX:-$HOME/.local}"
make_default=0
for arg in "$@"; do
    case "$arg" in
        --default) make_default=1 ;;
        -h|--help) echo "usage: $0 [--default]   (BUILD_DIR, PREFIX override the defaults)"; exit 0 ;;
        *) echo "unknown option: $arg" >&2; exit 2 ;;
    esac
done

cmake -S "$here" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DMITEMITE_BUILD_TESTS=OFF -DMITEMITE_BUILD_BENCH=OFF ${CMAKE_ARGS:-}
cmake --build "$build"
cmake --install "$build"

apps="$prefix/share/applications"
command -v update-desktop-database >/dev/null && update-desktop-database "$apps" || true
command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q -t "$prefix/share/icons/hicolor" || true

if [[ $make_default == 1 ]]; then
    "$here/packaging/default-apps.sh" set "$apps/hx-mitemite.desktop"
fi
echo "installed: $prefix/bin/hx-mitemite"
