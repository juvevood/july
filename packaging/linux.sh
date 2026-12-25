#!/usr/bin/env bash
set -euo pipefail

case "$(uname -m)" in
    x86_64) arch=x64 ;;
    aarch64) arch=arm64 ;;
    *) echo "Unsupported Linux architecture" >&2; exit 1 ;;
esac

cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=OFF -DJULY_NATIVE=OFF -DJULY_LTO=OFF
cmake --build build-linux --target july --parallel 2

stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
DESTDIR="$stage" cmake --install build-linux --prefix /july --strip
bundle="$stage/july"
sed -i 's/^Icon=.*/Icon=july/' "$bundle/share/applications/july.desktop"
version=$("$bundle/bin/july" --version)
version=${version#july }
[[ -z ${TAG:-} || $TAG == "v$version" ]] || { echo "Tag $TAG does not match $version" >&2; exit 1; }
ldd "$bundle/bin/july" | awk '/=>/ {print $1}' | sort -u > "$bundle/runtime-libraries.txt"
mkdir -p dist
tar -czf "dist/july-v$version-linux-$arch.tar.gz" -C "$stage" july
