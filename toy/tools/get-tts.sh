#!/usr/bin/env bash
# Downloads the toy-sim's neural voices on Linux x64 (see get-tts.ps1 for the
# list): Supertonic 3 and the Piper Russian voices, plus the sherpa-onnx
# runtime if get-stt has not fetched it. Piper voices need eSpeak NG for
# phonemes: install it with your package manager (libespeak-ng1).
# Usage, from the repository root: toy/tools/get-tts.sh [dir] [stt-dir]
set -euo pipefail
DIR="${1:-.toy-sim/tts}"
STT="${2:-.toy-sim/stt}"
VERSION=v2.0.4   # must match toy/backends/sim/third_party/sherpa-onnx/c-api.h
BASE=https://github.com/k2-fsa/sherpa-onnx/releases/download
SUPERTONIC=sherpa-onnx-supertonic-3-tts-int8-2026-05-11
mkdir -p "$DIR" "$STT/lib"
TMP="$DIR/download"
mkdir -p "$TMP"

if [ ! -f "$STT/lib/libsherpa-onnx-c-api.so" ]; then
  LIB=sherpa-onnx-$VERSION-linux-x64-shared
  echo "Downloading sherpa-onnx $VERSION runtime..."
  curl -fL -o "$TMP/$LIB.tar.bz2" "$BASE/$VERSION/$LIB.tar.bz2"
  tar -xjf "$TMP/$LIB.tar.bz2" -C "$TMP"
  cp -a "$TMP/$LIB/lib/"*.so* "$STT/lib/"
fi

if [ ! -f "$DIR/supertonic-3/voice.bin" ]; then
  echo "Downloading Supertonic 3 (about 130 MB)..."
  curl -fL -o "$TMP/s.tar.bz2" "$BASE/tts-models/$SUPERTONIC.tar.bz2"
  tar -xjf "$TMP/s.tar.bz2" -C "$TMP"
  rm -rf "$DIR/supertonic-3"
  mv "$TMP/$SUPERTONIC" "$DIR/supertonic-3"
fi

for v in irina denis dmitri ruslan; do
  NAME=vits-piper-ru_RU-$v-medium
  DEST="$DIR/piper-ru_RU-$v-medium"
  [ -f "$DEST/tokens.txt" ] && continue
  echo "Downloading Piper voice $v (about 65 MB)..."
  curl -fL -o "$TMP/p.tar.bz2" "$BASE/tts-models/$NAME.tar.bz2"
  tar -xjf "$TMP/p.tar.bz2" -C "$TMP"
  rm -rf "$TMP/$NAME/espeak-ng-data" "$DEST"
  mv "$TMP/$NAME" "$DEST"
done

rm -rf "$TMP"
echo "Voices are ready in $DIR. Try: ./build/toy/toy-sim --list-voices"
