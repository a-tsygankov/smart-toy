#!/usr/bin/env bash
# Downloads the toy-sim's neural voices on Linux x64 or macOS (see get-tts.ps1
# for the list): Supertonic 3, the Piper Russian voices, tiny-voca (the
# AMOLED ESP32 device's English voice) and tiny-voca-ru, plus the sherpa-onnx
# runtime if get-stt has not fetched it. Piper voices need eSpeak NG for
# phonemes: install it with your package manager (libespeak-ng1 on Linux,
# brew install espeak-ng on macOS).
# Each voice is fetched only if it is missing or incomplete, so running it
# again downloads just the voices you do not have yet.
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
trap 'rm -rf "$TMP"' EXIT
have() { echo "$1: already downloaded"; }

case "$(uname -s)" in
  Darwin) LIB=sherpa-onnx-$VERSION-osx-universal2-shared-lib; EXT=dylib ;;  # Apple silicon and Intel
  *)      LIB=sherpa-onnx-$VERSION-linux-x64-shared; EXT=so ;;
esac
if [ -f "$STT/lib/libsherpa-onnx-c-api.$EXT" ]; then
  have "sherpa-onnx $VERSION runtime"
else
  echo "Downloading sherpa-onnx $VERSION runtime..."
  curl -fL -o "$TMP/$LIB.tar.bz2" "$BASE/$VERSION/$LIB.tar.bz2"
  tar -xjf "$TMP/$LIB.tar.bz2" -C "$TMP"
  cp -a "$TMP/$LIB/lib/"*."$EXT"* "$STT/lib/"
fi

supertonic_ok() {
  local d="$DIR/supertonic-3" f
  for f in tts.json voice.bin unicode_indexer.bin duration_predictor text_encoder vector_estimator vocoder; do
    case $f in *.*) [ -f "$d/$f" ] || return 1 ;;
               *)   [ -f "$d/$f.int8.onnx" ] || [ -f "$d/$f.onnx" ] || return 1 ;; esac
  done
}
if supertonic_ok; then
  have "Supertonic 3"
else
  echo "Downloading Supertonic 3 (about 130 MB)..."
  curl -fL -o "$TMP/s.tar.bz2" "$BASE/tts-models/$SUPERTONIC.tar.bz2"
  tar -xjf "$TMP/s.tar.bz2" -C "$TMP"
  rm -rf "$DIR/supertonic-3"
  mv "$TMP/$SUPERTONIC" "$DIR/supertonic-3"
fi

for v in irina denis dmitri ruslan; do
  NAME=vits-piper-ru_RU-$v-medium
  DEST="$DIR/piper-ru_RU-$v-medium"
  if [ -f "$DEST/tokens.txt" ] && ls "$DEST"/*.onnx >/dev/null 2>&1; then have "Piper voice $v"; continue; fi
  echo "Downloading Piper voice $v (about 65 MB)..."
  curl -fL -o "$TMP/p.tar.bz2" "$BASE/tts-models/$NAME.tar.bz2"
  tar -xjf "$TMP/p.tar.bz2" -C "$TMP"
  rm -rf "$TMP/$NAME/espeak-ng-data" "$DEST"
  mv "$TMP/$NAME" "$DEST"
done

# tiny-voca, the AMOLED ESP32 device's English voice (about 10 MB), at the
# revision bench/voice-eval/fetch_deps.sh pins, checked by SHA-256.
TV_HF=https://huggingface.co/ngxson/tiny-voca-esp32s3/resolve/40b9e14bbd88497addf431e078231e96500e81e7
sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
mkdir -p "$DIR/tiny-voca"
TV_NEW=0
for pair in tvoca.bin:c09db3a800cfc1c1a966908f131dc2c0dd908fe418d341bc6986cb2d9518d769 \
            phonemizer.bin:4a7b6da12506e902295e7509a1962d97cf3163ab17b46c46dea031524d680573; do
  f=${pair%%:*}; want=${pair#*:}
  [ -f "$DIR/tiny-voca/$f" ] && [ "$(sha256 "$DIR/tiny-voca/$f")" = "$want" ] && continue
  echo "Downloading tiny-voca $f..."; TV_NEW=1
  curl -fL -o "$TMP/$f" "$TV_HF/$f"
  if [ "$(sha256 "$TMP/$f")" != "$want" ]; then echo "tiny-voca $f: checksum mismatch" >&2; exit 1; fi
  mv "$TMP/$f" "$DIR/tiny-voca/$f"
done
[ "$TV_NEW" = 0 ] && have "tiny-voca"

# tiny-voca-ru (egnch/tiny-voca-ru, Apache-2.0): Russian voices F and M. Its
# front end is a Python package, so it goes into a virtual environment here.
# Needs Python 3.11-3.14 (onnxruntime has no wheels for newer ones yet).
RU="$DIR/tiny-voca-ru"
RU_HF=https://huggingface.co/egnch/tiny-voca-ru/resolve/406538817cc365e55b6571c12b81ca74e4cb878c
PY=""
for c in python3.13 python3.12 python3.14 python3.11 python3; do
  if command -v "$c" >/dev/null && "$c" -c 'import sys; sys.exit(not (3, 11) <= sys.version_info[:2] <= (3, 14))'; then PY=$c; break; fi
done
# A failure here (no venv module, offline pip, a bad download) skips these
# voices only; the rest of the script still runs. set -e does not apply
# inside a function called with ||, so every step checks itself.
install_tiny_voca_ru() {
  local f want pair new=0
  if [ -x "$RU/venv/bin/tiny-voca-ru-speak" ] && "$RU/venv/bin/python" -c 'import tiny_voca_ru, onnxruntime' 2>/dev/null; then
    have "tiny-voca-ru 0.2.3 (Python package)"
  else
    # A venv whose Python moved or was upgraded away cannot run: rebuild it.
    echo "Installing tiny-voca-ru 0.2.3 with $PY..."
    rm -rf "$RU/venv"
    if ! { "$PY" -m venv "$RU/venv" &&
           "$RU/venv/bin/pip" install -q --disable-pip-version-check "tiny-voca-ru[onnx]==0.2.3"; }; then
      rm -rf "$RU/venv"
      echo "tiny-voca-ru: could not install the Python package (on Debian/Ubuntu: sudo apt install python3-venv)" >&2
      return 1
    fi
  fi
  mkdir -p "$RU/onnx" || return 1
  for pair in onnx/model.onnx:52427c7cba5cd0ae92634d93fd52ed7fb42935617bb3393f0d89a9d069210f42 \
              onnx/omograph.onnx:420bb1c83a5c3b5de01692fc7f73be333c6ffb181c30fe32b42294ebaa205b7d \
              onnx/model.json:7d2e5e81352cc4bf84dad569dc52ce5d1e444e3010685564bdb68b38c68d5ee7; do
    f=${pair%%:*}; want=${pair#*:}
    [ -f "$RU/$f" ] && [ "$(sha256 "$RU/$f")" = "$want" ] && continue
    echo "Downloading tiny-voca-ru $f..."; new=1
    curl -fL -o "$TMP/ru.part" "$RU_HF/$f" || return 1
    if [ "$(sha256 "$TMP/ru.part")" != "$want" ]; then echo "tiny-voca-ru $f: checksum mismatch" >&2; return 1; fi
    mv "$TMP/ru.part" "$RU/$f" || return 1
  done
  for f in LICENSE NOTICE; do [ -f "$RU/$f" ] || curl -fsSL -o "$RU/$f" "$RU_HF/$f" || return 1; done
  [ "$new" = 0 ] && have "tiny-voca-ru model"
  return 0
}
if [ -z "$PY" ]; then
  echo "tiny-voca-ru skipped: needs Python 3.11-3.14 (brew install python@3.13)"
else
  install_tiny_voca_ru || echo "tiny-voca-ru skipped (see above); the other voices are unaffected" >&2
fi

# tiny-voca-ru Supertonic (F1-F5): tiny-voca-ru fine-tuned on Supertonic 3's
# female voices (OpenRAIL-M, see toy/README.md). Training takes about 2 hours,
# so the result is in the repository (toy/voices/, Git LFS); this copies it in,
# first fetching it with git lfs pull if only LFS pointers are checked out.
# Rebuild it with toy/tools/train-tinyvoca-supertonic/train.sh.
ST_SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/toy/voices/tiny-voca-ru-supertonic"
ST_DST="$DIR/tiny-voca-ru-supertonic"
if [ ! -f "$ST_SRC/model.onnx" ]; then
  echo "tiny-voca-ru Supertonic: not in this checkout (toy/voices/tiny-voca-ru-supertonic)"
elif head -c 40 "$ST_SRC/model.onnx" | grep -q "git-lfs" && ! git lfs version >/dev/null 2>&1; then
  echo "tiny-voca-ru Supertonic: needs Git LFS, which is not installed. Install it" >&2
  echo "  (brew install git-lfs, or sudo apt install git-lfs), then run: git lfs install && git lfs pull" >&2
elif head -c 40 "$ST_SRC/model.onnx" | grep -q "git-lfs" && \
     ! { echo "Fetching tiny-voca-ru Supertonic from Git LFS..." &&
         git -C "$ST_SRC" lfs pull --include "toy/voices/tiny-voca-ru-supertonic/**" &&
         ! head -c 40 "$ST_SRC/model.onnx" | grep -q "git-lfs"; }; then
  echo "tiny-voca-ru Supertonic: git lfs pull failed; only Git LFS pointers are checked out" >&2
elif [ -f "$ST_DST/model.onnx" ] && [ -f "$ST_DST/int8/model.onnx" ] && [ -f "$ST_DST/LICENSE-tiny-voca-ru" ] && \
     cmp -s "$ST_SRC/model.onnx" "$ST_DST/model.onnx" && cmp -s "$ST_SRC/int8/model.onnx" "$ST_DST/int8/model.onnx"; then
  have "tiny-voca-ru Supertonic (fp32 model.onnx, int8 int8/model.onnx)"
else
  echo "Installing tiny-voca-ru Supertonic (F1-F5, fp32 and int8) from toy/voices..."
  mkdir -p "$ST_DST/int8"
  cp "$ST_SRC/model.onnx" "$ST_SRC/model.json" "$ST_SRC/LICENSE" "$ST_SRC/NOTICE" \
     "$ST_SRC/LICENSE-tiny-voca-ru" "$ST_SRC/NOTICE-tiny-voca-ru" "$ST_DST/"
  cp "$ST_SRC/int8/model.onnx" "$ST_SRC/int8/model.json" "$ST_DST/int8/"
fi

echo "Voices are ready in $DIR. Try: ./build/toy/toy-sim --list-voices"
