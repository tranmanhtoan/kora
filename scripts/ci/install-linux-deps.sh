#!/usr/bin/env bash
set -euo pipefail

export DEBIAN_FRONTEND=noninteractive
sudo apt-get update -qq
sudo apt-get install -y -qq --no-install-recommends \
    build-essential ninja-build mold extra-cmake-modules gettext pkg-config file binutils dpkg-dev curl librsvg2-bin patchelf \
    python3-pip ccache libgl-dev libegl-dev libvulkan-dev libxkbcommon-dev libxkbcommon-x11-dev libwayland-dev libdbus-1-dev \
    libfontconfig1-dev libfreetype-dev libx11-dev libx11-xcb-dev libxcb1-dev libxcb-cursor0 libxcb-icccm4 libxcb-image0 \
    libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 libxcb-shape0 libxcb-xinerama0 libxcb-xkb1 libxrandr2 libpulse0 libva2 \
    libva-drm2 libssl-dev liblzma-dev zlib1g-dev libzstd-dev libopenh264-dev libsodium-dev libcurl4t64 xvfb xauth \
    dbus-daemon dbus-bin cppcheck fonts-dejavu-core appstream desktop-file-utils

archive="$(mktemp)"
curl -fsSL --retry 5 https://github.com/Kitware/CMake/releases/download/v3.31.6/cmake-3.31.6-linux-x86_64.tar.gz -o "$archive"
echo "5a1133ff103c71eb5120e2cc3de922733e7d8a26a98ae716397e8676adb367bf  $archive" | sha256sum -c -
mkdir -p "$HOME/cmake331"
tar -xzf "$archive" -C "$HOME/cmake331" --strip-components=1
rm "$archive"
echo "$HOME/cmake331/bin" >> "$GITHUB_PATH"
