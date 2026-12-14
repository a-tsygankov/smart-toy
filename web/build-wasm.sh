#!/usr/bin/env bash
# Builds toy/ to WebAssembly and copies it into public/. Needs emsdk on PATH
# (source emsdk_env.sh), or EMSDK set.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/.." && pwd)"
emcmake cmake -S "$root/toy" -B "$root/build/web" -DCMAKE_BUILD_TYPE=Release
cmake --build "$root/build/web" -j
cp "$root/build/web/toy-web.js" "$root/build/web/toy-web.wasm" "$here/public/"
echo "copied toy-web.js and toy-web.wasm to web/public"
