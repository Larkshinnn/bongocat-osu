#!/usr/bin/env bash
# Build SFML 2.6 (shared libraries) from source into BongoCatMver/third_party/sfml-<version>.
#
# The app needs SFML 2.x, but MSYS2 now ships SFML 3 as mingw-w64-ucrt-x86_64-sfml. CI uses
# this script; locally it is only needed when your MSYS2 no longer has SFML 2.
# build-mode2.sh picks the result up automatically.
#
# Requires MSYS2 UCRT64 with:
#   pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,freetype,openal,flac,libvorbis,libogg}
set -euo pipefail
VERSION=2.6.2
cd "$(dirname "$0")/.."
PREFIX="$PWD/third_party/sfml-$VERSION"

if [ -f "$PREFIX/lib/libsfml-graphics.a" ]; then
  echo "SFML $VERSION already built in $PREFIX"
  exit 0
fi

mkdir -p third_party/src
cd third_party/src
if [ ! -d "SFML-$VERSION" ]; then
  curl -fsSL -o "sfml-$VERSION.tar.gz" "https://github.com/SFML/SFML/archive/refs/tags/$VERSION.tar.gz"
  # the macOS / iOS frameworks contain symlinks that tar cannot create on Windows; not needed here
  tar xzf "sfml-$VERSION.tar.gz" --exclude='SFML-*/extlibs/libs-osx' --exclude='SFML-*/extlibs/libs-ios'
fi
# system dependencies (freetype, openal, flac, vorbis from MSYS2) instead of SFML's bundled
# prebuilt ones, which target an older MinGW runtime
cmake -S "SFML-$VERSION" -B "build-$VERSION" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$PREFIX" \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_CXX_FLAGS="-include cstdint" \
  -DBUILD_SHARED_LIBS=ON \
  -DSFML_USE_SYSTEM_DEPS=ON \
  -DSFML_BUILD_NETWORK=OFF \
  -DSFML_BUILD_EXAMPLES=OFF \
  -DSFML_BUILD_DOC=OFF
cmake --build "build-$VERSION"
cmake --install "build-$VERSION"
echo "SFML $VERSION installed to $PREFIX"
