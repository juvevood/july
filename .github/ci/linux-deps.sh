#!/usr/bin/env bash
set -euo pipefail

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
    ca-certificates git cmake ninja-build g++-16 pkg-config glslc \
    libcurl4-openssl-dev libssl-dev zlib1g-dev libsystemd-dev libsqlite3-dev \
    libavformat-dev libavcodec-dev libavutil-dev libmpg123-dev libflac-dev \
    libfdk-aac-dev libogg-dev libopus-dev libvorbis-dev libpipewire-0.3-dev libtag-dev \
    libvulkan-dev libwayland-dev libwayland-bin wayland-protocols libxkbcommon-dev \
    libfreetype-dev libharfbuzz-dev libfontconfig-dev libpng-dev libjpeg-dev \
    libturbojpeg0-dev libwebp-dev libgif-dev libqrencode-dev
