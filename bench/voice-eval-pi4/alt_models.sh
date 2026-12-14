#!/usr/bin/env bash
# Larger models than the ESP32 pair, on the Pi 4, with the same tests. The Pi only runs things; nothing is built there.
# Needs ffmpeg, ffprobe and python3 on the Pi.
#
#   ./alt_models.sh fetch     on the Mac: download Piper (aarch64), its voices and the Whisper models into alt/ (git-ignored);
#                             build whisper.cpp with build_whisper.sh in an arm64 container; then rsync alt/ to the Pi
#   ./alt_models.sh oido      Oído models and modes on real speech (LibriSpeech sample in libri/, see README)
#   ./alt_models.sh piper     Piper voices: speed and the 8-phrase loopback through Oído v2b (same as tiny-voca)
#   ./alt_models.sh whisper   whisper.cpp on real speech, CPU (and Vulkan if built with GPU=1)
#
# Pinned: piper-tts 1.9.1 (OHF-Voice/piper1-gpl, GPL-3.0; wheels in alt/wheels), whisper.cpp v1.9.6 (MIT), voices from rhasspy/piper-voices, Whisper ggml
# models from ggerganov/whisper.cpp (MIT). Each voice has its own dataset license (MODEL_CARD next to the .onnx).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
A="$here/alt"
M="$here/../voice-eval/models"
O="$here/../voice-eval/third_party/oido/models"
B="$here/build/pi_voice_bench"
L="$here/libri"
mkdir -p "$A"
VOICES="en_US-hfc_female-medium en_US-amy-medium en_US-lessac-high"
WHISPER_TAG=v1.9.6
WMODELS="tiny.en base.en small.en"   # downloaded; quantized to q8_0 with whisper-quantize (build_whisper.sh)
WRUN="tiny.en-q8_0 base.en-q8_0"      # f16 and q5_0 are slower on the A72 (no FP16 arithmetic); small.en: one clip only
PHRASES=("Hello, my name is Toy." "What is the weather like today?" "Please tell me a story about a little dragon."
  "The quick brown fox jumps over the lazy dog." "Can you sing a song with me?" "I would like to play a game of colors."
  "Seven green apples and three red balloons." "Good night, see you tomorrow morning.")

voice_url() {  # en_US-hfc_female-medium -> en/en_US/hfc_female/medium/en_US-hfc_female-medium
  local v=$1 lang=${1%%-*} rest=${1#*-}; local name=${rest%-*} q=${rest##*-}
  echo "https://huggingface.co/rhasspy/piper-voices/resolve/main/${lang%%_*}/$lang/$name/$q/$v"
}

fetch() {
  [ -n "$(ls "$A"/wheels/piper_tts-*.whl 2>/dev/null)" ] || python3 -m pip download -q --dest "$A/wheels" --platform manylinux_2_28_aarch64 \
    --platform manylinux2014_aarch64 --python-version 3.10 --implementation cp --only-binary=:all: piper-tts==1.9.1
  for v in $VOICES; do
    for ext in onnx onnx.json; do [ -f "$A/$v.$ext" ] || curl -fsSL -o "$A/$v.$ext" "$(voice_url $v).$ext"; done
    [ -f "$A/$v.MODEL_CARD" ] || curl -fsSL -o "$A/$v.MODEL_CARD" "$(dirname "$(voice_url $v)")/MODEL_CARD" || true
  done
  for w in $WMODELS; do
    [ -f "$A/ggml-$w.bin" ] || curl -fsSL -o "$A/ggml-$w.bin" "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-$w.bin"
  done
  echo "fetched into $A"
}

oido() {
  local T=(--tts "$M/tvoca.bin" --phon "$M/phonemizer_trim.bin")
  r() { echo "## $*"; "$B" "${T[@]}" "$@" --eval "$L" | grep EVAL_TOTAL; }
  r --asr "$M/oido_v2b.tnm" --lm "$M/oido_v2.tlm"
  r --asr "$M/oido_v2a.tnm" --lm "$M/oido_v2.tlm"
  r --asr "$M/oido_v2a.tnm" --lm "$M/oido_v2.tlm" --beam 4 --topk 6
  r --asr "$M/oido_v2a.tnm" --lm "$M/oido_v2.tlm" --beam 4 --topk 6 --chunk 16
  r --asr "$M/oido_v2a.tnm" --lm "$M/oido_v2.tlm" --beam 4 --topk 6 --utterance
  r --asr "$O/oido_stream.tnm" --lm "$O/nemo_lm.tlm" --beam 4 --topk 6
  r --asr "$O/oido_stream.tnm" --lm "$O/nemo_lm.tlm" --beam 4 --topk 6 --utterance
  r --asr "$O/nemo8.tnm" --lm "$O/nemo_lm.tlm" --beam 4 --topk 6 --utterance
}

piper() {  # piper-tts 1.9 wheels (alt/wheels, downloaded on the Mac) in a venv: the 2023 piper binary rejects today's voices
  [ -x "$A/venv/bin/python" ] || { python3 -m venv "$A/venv" && "$A/venv/bin/pip" -q install --no-index --find-links "$A/wheels" piper-tts; }
  for v in $VOICES; do
    for th in 1 4; do
      local d="$A/loop-$v-t$th"; rm -rf "$d"
      echo "## $v, $th thread(s)"
      "$A/venv/bin/python" -I "$here/piper_bench.py" "$A/$v.onnx" "$d" $th
    done
    local d="$A/loop-$v-t1"
    for f in "$d"/L*.wav; do ffmpeg -loglevel error -y -i "$f" -ar 16000 -ac 1 -c:a pcm_s16le "$f.16k.wav" && mv "$f.16k.wav" "$f"; done
    echo "## $v loopback through Oído v2b (ESP32 setting)"
    "$B" --tts "$M/tvoca.bin" --phon "$M/phonemizer_trim.bin" --asr "$M/oido_v2b.tnm" --lm "$M/oido_v2.tlm" --eval "$d" | grep -E 'HYP|EVAL_TOTAL'
  done
}

whisper() {
  local py='
import re, sys
def norm(s):
    s = s.lower().replace("-", " ")
    return re.sub(r"[^a-z0-9\x27 ]", " ", s).split()
def ed(r, h):
    d = list(range(len(h) + 1))
    for i in range(1, len(r) + 1):
        p, d[0] = d[0], i
        for j in range(1, len(h) + 1):
            p, d[j] = d[j], min(d[j] + 1, d[j-1] + 1, p + (r[i-1] != h[j-1]))
    return d[len(h)]
refs = dict(l.rstrip("\n").split("\t", 1) for l in open(sys.argv[1]))
E = N = 0
for l in open(sys.argv[2]):
    k, h = l.rstrip("\n").split("\t", 1) if "\t" in l else (l.strip(), "")
    r = norm(refs[k]); E += ed(r, norm(h)); N += len(r)
print("WER %.4f (%d / %d)" % (E / N, E, N))'
  for build in cpu vk; do
    local cli="$A/whisper-$build"; [ -x "$cli" ] || continue
    for w in $WRUN; do
      local th=4 out="$A/whisper-$build-$w.tsv" args=()
      for f in "$L"/*.wav; do args+=(-f "$f"); done
      rm -f "$L"/*.wav.txt
      local s e; s=$(date +%s.%N)
      "$cli" -m "$A/ggml-$w.bin" -t $th -l en -bs 1 -bo 1 -np -otxt "${args[@]}" >/dev/null 2>"$A/whisper-$build-$w.log"   # one process, one model load
      e=$(date +%s.%N)
      : >"$out"
      for f in "$L"/*.wav; do printf '%s\t%s\n' "$(basename "$f" .wav)" "$(tr '\n' ' ' <"$f.txt")" >>"$out"; done
      rm -f "$L"/*.wav.txt
      local secs audio
      secs=$(awk -v s=$s -v e=$e 'BEGIN{print e-s}')
      audio=$(for f in "$L"/*.wav; do ffprobe -v error -show_entries format=duration -of csv=p=0 "$f"; done | awk '{a+=$1} END {print a}')
      echo "## whisper $w ($build, $th threads): $(python3 -I -c "$py" "$L/refs.tsv" "$out") | $(printf %.0f "$secs") s for $(printf %.0f "$audio") s of audio, RTF $(awk -v a=$secs -v b=$audio 'BEGIN{printf "%.3f", a/b}') | $(grep -E 'load time|total time' "$A/whisper-$build-$w.log" | tr -s ' ' | tr '\n' ' ')"
  done
  done
}

"${1:-oido}"
