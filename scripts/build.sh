#!/bin/sh
# Builds Cobaltium.vpk with the official VitaSDK Docker image.
# Usage: scripts/build.sh [extra CMAKE_C_FLAGS]
# Needs runtime/ from scripts/prepare_runtime.py.
set -e
cd "$(dirname "$0")/.."
[ -f runtime/libcobalt.so ] || { echo "runtime/libcobalt.so missing: run scripts/prepare_runtime.py first"; exit 1; }
ROOT=$(pwd)
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) ROOT=$(cygpath -w "$ROOT");; esac
MSYS_NO_PATHCONV=1 docker run --rm -v "$ROOT:/src" -e VITASDK=/usr/local/vitasdk vitasdk/vitasdk:latest sh -lc "
  set -e
  cd /src/third_party/vitaGL
  [ -f libvitaGL.a ] || make -j4 NO_SPLASHSCREEN=1 HAVE_VITA3K_SUPPORT=1 HAVE_SHADER_CACHE=1
  cd /src
  cmake -S . -B build '-DCMAKE_C_FLAGS=$1'
  cmake --build build -j4"
echo "VPK: build/Cobaltium.vpk"
