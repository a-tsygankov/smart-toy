#!/usr/bin/env bash
# Downloads speech recognition for toy-sim on Linux x64 or macOS: the sherpa-onnx
# runtime and NVIDIA Parakeet TDT 0.6B v3 (int8, Russian + English, ~490 MB).
# Usage, from the repository root: toy/tools/get-stt.sh [DIR]   (default .toy-sim/stt)
set -euo pipefail
DIR="${1:-.toy-sim/stt}"
VERSION=v2.0.4   # must match toy/backends/sim/third_party/sherpa-onnx/c-api.h
case "$(uname -s)" in
  Darwin) LIB=sherpa-onnx-$VERSION-osx-universal2-shared-lib; EXT=dylib ;;  # Apple silicon and Intel
  *)      LIB=sherpa-onnx-$VERSION-linux-x64-shared-lib; EXT=so ;;
esac
MODEL=sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8
BASE=https://github.com/k2-fsa/sherpa-onnx/releases/download

mkdir -p "$DIR"
TMP="$DIR/download"
mkdir -p "$TMP"
if [ ! -f "$DIR/lib/libsherpa-onnx-c-api.$EXT" ]; then
  echo "Downloading sherpa-onnx $VERSION runtime..."
  curl -fL -o "$TMP/$LIB.tar.bz2" "$BASE/$VERSION/$LIB.tar.bz2"
  tar -xjf "$TMP/$LIB.tar.bz2" -C "$TMP"
  rm -rf "$DIR/lib" && mv "$TMP/$LIB/lib" "$DIR/lib"
fi
if [ ! -f "$DIR/model/tokens.txt" ]; then
  echo "Downloading the Parakeet v3 model (about 490 MB)..."
  curl -fL -o "$TMP/$MODEL.tar.bz2" "$BASE/asr-models/$MODEL.tar.bz2"
  tar -xjf "$TMP/$MODEL.tar.bz2" -C "$TMP"
  rm -rf "$DIR/model" && mv "$TMP/$MODEL" "$DIR/model"
fi
rm -rf "$TMP"
echo "Speech recognition is ready in $DIR"
