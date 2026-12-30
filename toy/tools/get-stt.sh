#!/usr/bin/env bash
# Downloads speech recognition for toy-sim on Linux x64 or macOS: the sherpa-onnx
# runtime and NVIDIA Parakeet TDT 0.6B v3 (int8, Russian + English, ~490 MB).
# Usage, from the repository root: toy/tools/get-stt.sh [--tinyasr] [DIR]   (default .toy-sim/stt)
#   --tinyasr  only the small TinyASR instead (Russian, English, Ukrainian; about 35 MB),
#              into DIR/tinyasr. It is compiled here: needs git and Rust (https://rustup.rs).
set -euo pipefail
TINYASR=0
DIR=
for a in "$@"; do
  case "$a" in
    --tinyasr) TINYASR=1 ;;
    -*) echo "unknown option: $a" >&2; exit 2 ;;
    *) [ -z "$DIR" ] || { echo "one folder at most: $DIR, $a" >&2; exit 2; }; DIR="$a" ;;
  esac
done
DIR="${DIR:-.toy-sim/stt}"
HERE="$(cd "$(dirname "$0")" && pwd)"
VERSION=v2.0.4   # must match toy/backends/sim/third_party/sherpa-onnx/c-api.h
case "$(uname -s)" in
  Darwin) LIB=sherpa-onnx-$VERSION-osx-universal2-shared-lib; EXT=dylib ;;  # Apple silicon and Intel
  *)      LIB=sherpa-onnx-$VERSION-linux-x64-shared-lib; EXT=so ;;
esac
MODEL=sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8
BASE=https://github.com/k2-fsa/sherpa-onnx/releases/download

mkdir -p "$DIR"
if [ "$TINYASR" = 1 ]; then
  # Must match toy/backends/sim/third_party/tinyasr/tinyasr.h and web/listen-files.mjs.
  COMMIT=c2e03f26442ab2e4b9e14c3919a85eede2f86d84
  TO="$DIR/tinyasr"
  if [ -f "$TO/libtinyasr.$EXT" ] && [ "$(cat "$TO/COMMIT" 2>/dev/null)" = "$COMMIT" ]; then
    echo "TinyASR is ready in $TO"
    exit 0
  fi
  for tool in git cargo; do
    command -v $tool >/dev/null || { echo "TinyASR is compiled here and needs $tool (Rust: https://rustup.rs)" >&2; exit 1; }
  done
  SRC="$(mktemp -d)"
  NEW="$TO.new"
  trap 'rm -rf "$SRC" "$NEW"' EXIT
  echo "Downloading TinyASR (about 35 MB)..."
  git -C "$SRC" init -q
  git -C "$SRC" remote add origin https://github.com/dkaraush/tinyasr.git
  # The repository holds the models of 75 languages: take only what is needed.
  git -C "$SRC" sparse-checkout set --no-cone /Cargo.toml /LICENSE /README.md /src/ /include/ \
    /models/en-ru-uk.tzf.gz /models/silero_vad.onnx.gz
  git -C "$SRC" fetch -q --depth 1 --filter=blob:none origin "$COMMIT"
  git -C "$SRC" checkout -q FETCH_HEAD
  echo "Compiling TinyASR..."
  (cd "$SRC" && cargo rustc --quiet --release --features c-api --lib --crate-type cdylib --target-dir "$SRC/target")
  # Complete before it takes the place of the one that works.
  rm -rf "$NEW" && mkdir -p "$NEW"
  gunzip -c "$SRC/models/en-ru-uk.tzf.gz" > "$NEW/en-ru-uk.tzf"
  gunzip -c "$SRC/models/silero_vad.onnx.gz" > "$NEW/silero_vad.onnx"
  cp "$SRC/LICENSE" "$SRC/target/release/libtinyasr.$EXT" \
    "$HERE/../backends/sim/third_party/tinyasr/LICENSE.silero-vad" "$NEW/"
  echo "$COMMIT" > "$NEW/COMMIT"
  rm -rf "$TO" && mv "$NEW" "$TO"
  echo "TinyASR is ready in $TO. Start toy-sim with --stt tinyasr"
  exit 0
fi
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
