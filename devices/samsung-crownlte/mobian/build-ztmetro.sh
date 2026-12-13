#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Build a Debian ztMETRO probe with private graphics libraries.
set -euo pipefail

repo=$(cd "$(dirname "$0")/../../.." && pwd)
drm=$(realpath "${1:?pass the verified libdrm 2.4.129 or newer source directory}")
pixman=$(realpath "${2:?pass the verified Pixman 0.46 or newer source directory}")
wlroots=$(realpath "${3:?pass the verified wlroots 0.20 source directory}")
mkdir -- "${4:?pass a new output directory}"
out=$(realpath "$4")
prefix="$out/prefix"
jobs=${JOBS:-$(nproc)}

export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
export LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
build_library() {
    local name=$1 source=$2
    shift 2
    meson setup "$out/$name" "$source" --prefix "$prefix" --libdir lib --wrap-mode=nofallback "$@"
    meson compile -C "$out/$name" -j "$jobs"
    meson install -C "$out/$name" --no-rebuild
}

build_library libdrm "$drm" -Dauto_features=disabled
build_library pixman "$pixman" -Dauto_features=disabled
build_library wlroots "$wlroots" -Dexamples=false -Dbackends=drm,libinput \
    -Drenderers=gles2 -Dallocators=gbm -Dxwayland=disabled
pkg-config --exists wlroots-0.20

cp -a "$repo/ztmetro" "$out/source"
make -C "$out/source" -j "$jobs" ztmetro
install -Dm755 "$out/source/ztmetro" "$out/bin/ztmetro"
mkdir -p "$out/screens" "$out/config"
env XDG_CONFIG_HOME="$out/config" ZTMETRO_SCALE=2 "$out/bin/ztmetro" --render "$out/screens"
test -s "$out/screens/nav.png" && test -s "$out/screens/shade.png"
