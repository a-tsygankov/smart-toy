#!/usr/bin/env bash
# One command for everything toy-sim speaks and listens with on Linux x64 or macOS.
# None of it is in git (it all lives in .toy-sim/, which is ignored): a fresh
# clone runs this once.
#   speech recognition: sherpa-onnx runtime + Parakeet TDT 0.6B v3   (get-stt.sh, ~520 MB)
#                       (the small TinyASR is separate: get-stt.sh --tinyasr)
#   neural voices:      Supertonic 3, Piper Irina/Denis/Dmitri/Ruslan, tiny-voca (English),
#                       tiny-voca-ru (Russian, in a Python venv)          (get-tts.sh, ~600 MB)
#   from the repo:      tiny-voca-ru Supertonic F1-F5 (fp32, int8; toy/voices, Git LFS), copied by get-tts.sh
#   local LLM:          Gemma 3 4B for llama.cpp or Ollama            (get-llm.sh, ~2.5 GB)
#   singing voice:      CHiAKi DiffSinger voicebank (RU + EN)         (get-sing.sh, ~450 MB; needs get-stt for ONNX Runtime)
#   system voices:      espeak-ng and libespeak-ng are checked only
#                       (Linux: apt install espeak-ng libespeak-ng1; macOS: brew install espeak-ng)
# Both download scripts skip what is already there, so running this again is cheap.
# Usage, from anywhere: toy/tools/get-models.sh [--check] [--no-stt] [--no-tts] [--no-llm] [--no-sing]
#   --check  only report what is present and what is missing; download nothing
set -euo pipefail
CHECK=0; STT=1; TTS=1; LLM=1; SING=1
for a in "$@"; do
  case "$a" in
    --check) CHECK=1 ;;
    --no-stt) STT=0 ;;
    --no-tts) TTS=0 ;;
    --no-llm) LLM=0 ;;
    --no-sing) SING=0 ;;
    *) echo "unknown option: $a" >&2; exit 2 ;;
  esac
done
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
case "$(uname -s)" in
  Darwin) EXT=dylib; ESPEAK_FIX="brew install espeak-ng" ;;
  *)      EXT=so;    ESPEAK_FIX="sudo apt install libespeak-ng1" ;;
esac
cd "$HERE/../.."   # the download scripts and toy-sim both use .toy-sim/ under the repository root

if [ "$CHECK" = 0 ]; then
  [ "$STT" = 1 ] && "$HERE/get-stt.sh"
  [ "$TTS" = 1 ] && "$HERE/get-tts.sh"
  [ "$LLM" = 1 ] && { "$HERE/get-llm.sh" || echo "local LLM not installed (optional); toy-sim uses the online providers"; }
  [ "$SING" = 1 ] && "$HERE/get-sing.sh"
fi

missing=0
report() {  # what, path, fix
  if [ -e "$2" ]; then printf '  ok       %s\n' "$1"
  else printf '  MISSING  %s  (%s)\n' "$1" "$3"; missing=$((missing + 1)); fi
}
echo
echo "Models in $(pwd)/.toy-sim:"
report "sherpa-onnx runtime"       .toy-sim/stt/lib/libsherpa-onnx-c-api.$EXT get-stt.sh
report "Parakeet v3 (recognition)" .toy-sim/stt/model/tokens.txt            get-stt.sh
report "CHiAKi singing voice (DiffSinger)" .toy-sim/sing/Chiaki/dsconfig.yaml get-sing.sh
report "Supertonic 3 (10 voices)"  .toy-sim/tts/supertonic-3/voice.bin      get-tts.sh
for v in irina denis dmitri ruslan; do
  report "Piper $v" ".toy-sim/tts/piper-ru_RU-$v-medium/tokens.txt" get-tts.sh
done
report "tiny-voca (English, 2 voices)" .toy-sim/tts/tiny-voca/tvoca.bin get-tts.sh
report "tiny-voca-ru model (2 voices)" .toy-sim/tts/tiny-voca-ru/onnx/model.onnx get-tts.sh
report "tiny-voca-ru Python package"   .toy-sim/tts/tiny-voca-ru/venv/bin/tiny-voca-ru-speak \
       "get-tts.sh; needs Python 3.11-3.14"
# In the repository (toy/voices/, Git LFS); get-tts.sh copies it into .toy-sim/tts.
if git lfs version >/dev/null 2>&1; then printf '  ok       Git LFS (for the tiny-voca-ru Supertonic voices in toy/voices)\n'
elif [ -e .toy-sim/tts/tiny-voca-ru-supertonic/model.onnx ] && [ -e .toy-sim/tts/tiny-voca-ru-supertonic/int8/model.onnx ]; then
  printf '  absent   Git LFS (not needed now: the tiny-voca-ru Supertonic voices are installed)\n'
else printf '  MISSING  Git LFS  (brew install git-lfs, or sudo apt install git-lfs; then git lfs install && git lfs pull)\n'; missing=$((missing + 1)); fi
report "tiny-voca-ru Supertonic fp32 (5 voices)" .toy-sim/tts/tiny-voca-ru-supertonic/model.onnx get-tts.sh
report "tiny-voca-ru Supertonic int8 (5 voices)" .toy-sim/tts/tiny-voca-ru-supertonic/int8/model.onnx get-tts.sh
# The local LLM is optional: the online providers work without it.
if "$HERE/get-llm.sh" --check >/dev/null 2>&1; then echo "  ok       local LLM (get-llm.sh)"
else echo "  missing  local LLM (optional; get-llm.sh)"; fi
espeak_lib=0
if [ "$EXT" = dylib ]; then
  for l in /opt/homebrew/lib/libespeak-ng.dylib /usr/local/lib/libespeak-ng.dylib; do [ -e "$l" ] && espeak_lib=1; done
elif ldconfig -p 2>/dev/null | grep -q libespeak-ng.so; then
  espeak_lib=1
fi
if [ "$espeak_lib" = 1 ]; then
  echo "  ok       libespeak-ng (Piper phonemes)"
else
  echo "  MISSING  libespeak-ng (Piper phonemes; $ESPEAK_FIX)"; missing=$((missing + 1))
fi
if command -v espeak-ng >/dev/null; then
  echo "  ok       espeak-ng program (fallback voice)"
else
  echo "  missing  espeak-ng program (optional fallback voice; ${ESPEAK_FIX/libespeak-ng1/espeak-ng})"
fi

echo
if [ "$missing" -gt 0 ]; then
  echo "$missing item(s) missing. Run without --check to download the models."
  [ "$CHECK" = 1 ] && exit 1
else
  echo "Everything is in place. Try: ./build/toy/toy-sim --list-voices"
fi
exit 0
