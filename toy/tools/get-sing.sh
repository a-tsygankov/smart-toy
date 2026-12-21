#!/usr/bin/env bash
# Downloads the toy's singing voice for toy-sim on Linux or macOS: the CHiAKi
# DiffSinger voicebank (Russian, English and more; about 450 MB, 490 MB unpacked)
# from its official page, https://huggingface.co/chiakic/chiaki-diffsinger.
# It runs on the ONNX Runtime that comes with speech recognition (get-stt.sh).
# Terms (terms.txt in the voicebank): free, may be used inside an app with
# credit "Vocal: CHiAKi (DiffSinger)"; not to be redistributed on its own, so it
# is downloaded here and never put in git.
# Usage, from the repository root: toy/tools/get-sing.sh [DIR]   (default .toy-sim/sing)
set -euo pipefail
DIR="${1:-.toy-sim/sing}"
VERSION=v1.8.1
SHA256=3fed3be7766f8f5c87be031fa808f74b7fdfa87a5db5fc3577839dcb84668ef8
URL=https://huggingface.co/chiakic/chiaki-diffsinger/resolve/$VERSION/Chiaki.zip

mkdir -p "$DIR"
if [ -f "$DIR/Chiaki/dsconfig.yaml" ] && grep -q "$VERSION" "$DIR/Chiaki/character.yaml" 2>/dev/null; then
  echo "The singing voice (CHiAKi $VERSION) is already in $DIR"
  exit 0
fi
TMP="$DIR/download"
mkdir -p "$TMP"
echo "Downloading the CHiAKi $VERSION voicebank (about 450 MB)..."
curl -fL -o "$TMP/Chiaki.zip" "$URL"
if command -v sha256sum >/dev/null; then sum=$(sha256sum "$TMP/Chiaki.zip" | cut -d' ' -f1)
else sum=$(shasum -a 256 "$TMP/Chiaki.zip" | cut -d' ' -f1); fi
if [ "$sum" != "$SHA256" ]; then
  echo "Checksum mismatch for Chiaki.zip ($sum); not installed." >&2
  rm -rf "$TMP"; exit 1
fi
rm -rf "$DIR/Chiaki" "$DIR/cache"   # sung phrases of an older voice go too
unzip -q "$TMP/Chiaki.zip" -d "$DIR"
rm -rf "$TMP"
echo "The singing voice is ready in $DIR/Chiaki"
