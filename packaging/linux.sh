#!/usr/bin/env bash
set -euo pipefail

case "$(uname -m)" in
    x86_64) arch=x64 ;;
    aarch64) arch=arm64 ;;
    *) echo "Unsupported Linux architecture" >&2; exit 1 ;;
esac

version=$(sed -nE 's/^project\(july VERSION ([0-9]+\.[0-9]+\.[0-9]+) .*/\1/p' CMakeLists.txt)
[[ -n $version ]] || { echo "Cannot read July version from CMakeLists.txt" >&2; exit 1; }
[[ -z ${TAG:-} || $TAG == "v$version" ]] || { echo "Tag $TAG does not match $version" >&2; exit 1; }

cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=OFF -DJULY_NATIVE=OFF -DJULY_LTO=OFF
cmake --build build-linux --target july --parallel 2

stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
DESTDIR="$stage" cmake --install build-linux --prefix /july --strip
bundle="$stage/july"
sed -i 's/^Icon=.*/Icon=july/' "$bundle/share/applications/july.desktop"
binary_version=$("$bundle/bin/july" --version)
[[ $binary_version == "july $version" ]] || { echo "Binary version $binary_version does not match $version" >&2; exit 1; }

# Bundle application libraries while keeping the desktop session, graphics
# driver, and glibc supplied by the host.
mkdir -p "$bundle/lib"
while IFS= read -r library; do
    case ${library##*/} in
        libc.so.*|libm.so.*|libdl.so.*|libpthread.so.*|librt.so.*|ld-linux*.so.*|libwayland*.so.*|libvulkan*.so.*|libpipewire*.so.*|libspa-*.so.*)
            continue
            ;;
    esac
    cp -L "$library" "$bundle/lib/${library##*/}"
done < <(ldd "$bundle/bin/july" | awk '/=> \/|^[[:space:]]*\// {print $3 ~ /^\// ? $3 : $1}' | sort -u)

# Resolve copied shared libraries and FFmpeg's private libraries beside themselves.
while IFS= read -r -d '' library; do
    patchelf --set-rpath '$ORIGIN' "$library"
done < <(find "$bundle/lib" "$bundle/lib/july" -type f -name '*.so*' -print0)
patchelf --set-rpath '$ORIGIN/../lib:$ORIGIN/../lib/july' "$bundle/bin/july"

ldd "$bundle/bin/july" | awk '/=>/ {print $1}' | sort -u > "$bundle/runtime-libraries.txt"
mkdir -p dist
tar -czf "dist/july-v$version-linux-$arch.tar.gz" -C "$stage" july
