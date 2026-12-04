#!/usr/bin/env bash
# Build the host reference TTS from the pinned upstream sanoTTS sources (unpatched).
set -euo pipefail
here="$(cd "$(dirname "$0")/../.." && pwd)"
src="$here/third_party/sanotts/arduino/src"
cc -O2 -DFSD_FAST_MATH -I"$src" "$here/tools/host/host_tts.c" "$src/snt_tts.c" "$src/snt_kernels_ref.c" -lm -o "$here/tools/host/host_tts"
echo "built tools/host/host_tts"
