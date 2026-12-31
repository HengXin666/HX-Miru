#!/usr/bin/env bash
# Builds the 补帧 (motion interpolation) stack the AppImage bundles into one prefix: VapourSynth (core, VSScript
# and its Python module), the RIFE ncnn-Vulkan VapourSynth plugin with the two models HX-MiteMite uses, and a libmpv
# built with the vapoursynth filter (Ubuntu's libmpv has none, as Ubuntu has no VapourSynth).
# Every source is pinned to a commit (git checks it by hash), the model files by sha256. Licenses land in
# <prefix>/share/licenses/<name>. Meant for the Ubuntu 24.04 CI runner, after the packages listed in
# .github/workflows/appimage.yml; packaging/build-appimage.sh picks the result up through MITEMITE_DEPS_PREFIX.
#
#   libmpv       mpv v0.41.0, the last release that builds against Ubuntu 24.04's libplacebo 6.338
#                (GPL-2.0-or-later build: Ubuntu's own libmpv is GPL too)
#   VapourSynth  R73, LGPL-2.1-or-later; the last release whose VSScript links libpython directly (R74+ looks for
#                a per-user vapoursynth.toml naming the Python, which an AppImage cannot provide)
#   RIFE plugin  styler00dollar/VapourSynth-RIFE-ncnn-Vulkan r9_mod_v33, MIT, with ncnn (BSD-3-Clause) and
#                glslang (BSD-3-Clause and others) from its submodules
#   models       rife-v4.6 and rife-v4.25-lite from the same commit, MIT (hzwer/Practical-RIFE)
#
# Environment:
#   MITEMITE_DEPS_PREFIX  install prefix (default build/deps/prefix); the CI caches it by this file's hash
#   MITEMITE_DEPS_SRC     source and build tree (default build/deps/src)
#   JOBS              parallel jobs (default nproc)
set -euo pipefail

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd -- "${HERE}/.." && pwd)"
PREFIX="${MITEMITE_DEPS_PREFIX:-${ROOT}/build/deps/prefix}"
SRC="${MITEMITE_DEPS_SRC:-${ROOT}/build/deps/src}"
JOBS="${JOBS:-$(nproc)}"
# The distribution's Python: its libpython and stdlib are what the AppImage bundles (a runner's toolcache Python
# earlier on PATH would otherwise win)
PYTHON="${PYTHON:-/usr/bin/python3}"

MPV_REPO=https://github.com/mpv-player/mpv
MPV_COMMIT=41f6a645068483470267271e1d09966ca3b9f413 # v0.41.0
VS_REPO=https://github.com/vapoursynth/vapoursynth
VS_COMMIT=76762f6a07d5169c21903972f67827fc108020ba # R73
RIFE_REPO=https://github.com/styler00dollar/VapourSynth-RIFE-ncnn-Vulkan
RIFE_COMMIT=c3ec6aabc07c8fa37a4f58d7fed9e2ad1fc1b13f # r9_mod_v33
# model directory, then sha256 of flownet.param and flownet.bin
RIFE_MODELS=(
    "rife-v4.6_ensembleFalse ae9b08af43fba97e27aa2c40c04c35b1a75f637b2d2b01a941fa94361ab25cbd 03393cf14fe6d0af015d24d93bae1e5925f2828cb3b6555300a132643c617aa5"
    "rife-v4.25-lite_ensembleFalse f750ec6723f05a800c8fb07ac0bf3537e741b6ff7fe61b3894e407bd10373a63 350a15e464bea5ad378e06c0fb43996e90a0d35653d5a6ef6bc980d832538fb7"
)

log() { printf '\033[1m==> %s\033[0m\n' "$*"; }
die() { echo "error: $*" >&2; exit 1; }

# checkout <repo> <commit> <dir> [sparse paths...]: a shallow fetch of exactly that commit
checkout() {
    local repo="$1" commit="$2" dir="$3"
    shift 3
    if [[ "$(git -C "${dir}" rev-parse HEAD 2>/dev/null || true)" == "${commit}" ]]; then return; fi
    rm -rf "${dir}"
    git init -q "${dir}"
    git -C "${dir}" remote add origin "${repo}"
    if [[ $# -gt 0 ]]; then
        git -C "${dir}" sparse-checkout set --no-cone "$@"
        git -C "${dir}" fetch -q --depth 1 --filter=blob:none origin "${commit}"
    else
        git -C "${dir}" fetch -q --depth 1 origin "${commit}"
    fi
    git -C "${dir}" checkout -q FETCH_HEAD
    [[ "$(git -C "${dir}" rev-parse HEAD)" == "${commit}" ]] || die "${repo} is not at ${commit}"
}

license() {
    local name="$1"
    shift
    mkdir -p "${PREFIX}/share/licenses/${name}"
    cp "$@" "${PREFIX}/share/licenses/${name}/"
}

build_vapoursynth() {
    log "VapourSynth R73"
    local d="${SRC}/vapoursynth"
    checkout "${VS_REPO}" "${VS_COMMIT}" "${d}"
    (
        cd "${d}"
        ./autogen.sh
        # vspipe stays: CI runs the script through it before mpv does
        PYTHON="${PYTHON}" ./configure --prefix="${PREFIX}" --disable-static --enable-vsscript --enable-python-module --enable-vspipe
        make -j"${JOBS}"
        make install
    )
    license vapoursynth "${d}/COPYING.LESSER"
}

build_rife() {
    log "RIFE ncnn-Vulkan plugin r9_mod_v33"
    local d="${SRC}/rife" spec name param bin
    local sparse=(/meson.build /meson_options.txt /LICENSE /RIFE/ /pkgconfig/ /subprojects/ /.gitmodules)
    for spec in "${RIFE_MODELS[@]}"; do sparse+=("/models/${spec%% *}/"); done
    checkout "${RIFE_REPO}" "${RIFE_COMMIT}" "${d}" "${sparse[@]}"
    git -C "${d}" submodule update -q --init --recursive --depth 1
    for spec in "${RIFE_MODELS[@]}"; do
        read -r name param bin <<<"${spec}"
        echo "${param}  ${d}/models/${name}/flownet.param" | sha256sum -c --quiet || die "sha256 mismatch: ${name}/flownet.param"
        echo "${bin}  ${d}/models/${name}/flownet.bin" | sha256sum -c --quiet || die "sha256 mismatch: ${name}/flownet.bin"
    done
    PKG_CONFIG_PATH="${PREFIX}/lib/pkgconfig" meson setup --reconfigure "${d}/build" "${d}" --prefix="${PREFIX}" \
        --buildtype=release
    ninja -C "${d}/build" -j"${JOBS}"
    ninja -C "${d}/build" install
    license rife-vapoursynth "${d}/LICENSE"
    license ncnn "${d}/subprojects/ncnn/LICENSE.txt"
    license glslang "${d}/subprojects/ncnn/glslang/LICENSE.txt"
}

build_mpv() {
    log "libmpv v0.41.0 with vapoursynth"
    local d="${SRC}/mpv"
    checkout "${MPV_REPO}" "${MPV_COMMIT}" "${d}"
    PKG_CONFIG_PATH="${PREFIX}/lib/pkgconfig" meson setup --reconfigure "${d}/build" "${d}" --prefix="${PREFIX}" \
        --libdir=lib --buildtype=release -Dlibmpv=true -Dcplayer=false -Dtests=false -Dmanpage-build=disabled \
        -Dhtml-build=disabled -Dpdf-build=disabled -Dvapoursynth=enabled -Dgpl=true
    ninja -C "${d}/build" -j"${JOBS}"
    ninja -C "${d}/build" install
    license mpv "${d}/Copyright" "${d}/LICENSE.GPL" "${d}/LICENSE.LGPL"
}

main() {
    mkdir -p "${PREFIX}" "${SRC}"
    build_vapoursynth
    build_rife
    build_mpv
    # what build-appimage.sh needs, and a record of what was built from what
    local f
    for f in lib/libmpv.so.2 lib/libvapoursynth-script.so.0 lib/libvapoursynth.so lib/vapoursynth/librife.so \
        lib/pkgconfig/mpv.pc; do
        [[ -e "${PREFIX}/${f}" ]] || die "missing after the build: ${PREFIX}/${f}"
    done
    compgen -G "${PREFIX}/lib/python3*/site-packages/vapoursynth*.so" >/dev/null || die "the VapourSynth Python module was not installed"
    printf 'mpv %s\nvapoursynth %s\nrife %s\n' "${MPV_COMMIT}" "${VS_COMMIT}" "${RIFE_COMMIT}" > "${PREFIX}/share/mitemite-deps.txt"
    log "done: ${PREFIX}"
}

main "$@"
