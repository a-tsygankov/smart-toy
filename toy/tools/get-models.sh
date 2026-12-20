#!/usr/bin/env bash
# One command for everything toy-sim speaks and listens with on Linux x64.
# None of it is in git (it all lives in .toy-sim/, which is ignored): a fresh
# clone runs this once.
#   speech recognition: sherpa-onnx runtime + Parakeet TDT 0.6B v3   (get-stt.sh, ~520 MB)
#   neural voices:      Supertonic 3, Piper Irina/Denis/Dmitri/Ruslan (get-tts.sh, ~400 MB)
#   system voices:      espeak-ng and libespeak-ng1 are checked only (apt install espeak-ng)
# Both download scripts skip what is already there, so running this again is cheap.
# Usage, from anywhere: toy/tools/get-models.sh [--check] [--no-stt] [--no-tts]
#   --check  only report what is present and what is missing; download nothing
set -euo pipefail
CHECK=0; STT=1; TTS=1
for a in "$@"; do
  case "$a" in
    --check) CHECK=1 ;;
    --no-stt) STT=0 ;;
    --no-tts) TTS=0 ;;
    *) echo "unknown option: $a" >&2; exit 2 ;;
  esac
done
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$HERE/../.."   # the download scripts and toy-sim both use .toy-sim/ under the repository root

if [ "$CHECK" = 0 ]; then
  [ "$STT" = 1 ] && "$HERE/get-stt.sh"
  [ "$TTS" = 1 ] && "$HERE/get-tts.sh"
fi

missing=0
report() {  # what, path, fix
  if [ -e "$2" ]; then printf '  ok       %s\n' "$1"
  else printf '  MISSING  %s  (%s)\n' "$1" "$3"; missing=$((missing + 1)); fi
}
echo
echo "Models in $(pwd)/.toy-sim:"
report "sherpa-onnx runtime"       .toy-sim/stt/lib/libsherpa-onnx-c-api.so get-stt.sh
report "Parakeet v3 (recognition)" .toy-sim/stt/model/tokens.txt            get-stt.sh
report "Supertonic 3 (10 voices)"  .toy-sim/tts/supertonic-3/voice.bin      get-tts.sh
for v in irina denis dmitri ruslan; do
  report "Piper $v" ".toy-sim/tts/piper-ru_RU-$v-medium/tokens.txt" get-tts.sh
done
if ldconfig -p 2>/dev/null | grep -q libespeak-ng.so; then
  echo "  ok       libespeak-ng (Piper phonemes)"
else
  echo "  MISSING  libespeak-ng (Piper phonemes; sudo apt install libespeak-ng1)"; missing=$((missing + 1))
fi
if command -v espeak-ng >/dev/null; then
  echo "  ok       espeak-ng program (fallback voice)"
else
  echo "  missing  espeak-ng program (optional fallback voice; sudo apt install espeak-ng)"
fi

echo
if [ "$missing" -gt 0 ]; then
  echo "$missing item(s) missing. Run without --check to download the models."
  [ "$CHECK" = 1 ] && exit 1
else
  echo "Everything is in place. Try: ./build/toy/toy-sim --list-voices"
fi
exit 0
