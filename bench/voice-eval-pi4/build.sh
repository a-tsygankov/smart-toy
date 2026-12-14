#!/usr/bin/env bash
# Build pi_voice_bench for the machine it runs on (Raspberry Pi 4: Linux aarch64, Cortex-A72), or inside an arm64
# container. Uses the engines and models that ../voice-eval/fetch_deps.sh fetched (pinned commits):
#
#   VOICE_EVAL=../voice-eval ./build.sh        -> build/pi_voice_bench      (int32/NEON tiny-voca kernels)
#                                                 build/pi_voice_bench_ref  (upstream reference kernels, QACC emulation)
#   STATIC=1 ./build.sh                         static binaries, to copy to a Pi with no compiler
#
# Needs cc, c++ and python3. -O3 (GCC 12 only vectorizes oido's int8 dot-product reductions at -O3: ASR is ~1.8x faster
# than -O2 with identical transcripts). No -ffast-math and -ffp-contract=off throughout, like oido's host build, so floating point
# matches across machines. -mcpu=cortex-a72 on aarch64: the A72 is ARMv8.0 (no SDOT), so nothing newer is emitted.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
ve="$(cd "${VOICE_EVAL:-$here/../voice-eval}" && pwd)"
tp="$ve/third_party"
out="$here/build"
[ -d "$tp/oido" ] && [ -d "$tp/tiny-voca" ] || { echo "run $ve/fetch_deps.sh first (or set VOICE_EVAL)"; exit 1; }

rm -rf "$out/src"
mkdir -p "$out/src/dizione"
asr="$tp/oido/esp32/components/tinyasr"
tv="$tp/tiny-voca/engine"
cp "$tp/tiny-voca/third_party/dizione/"*.{cpp,h,inc} "$out/src/dizione/" 2>/dev/null || cp "$tp/tiny-voca/third_party/dizione/"*.{cpp,h} "$out/src/dizione/"
python3 "$ve/patches/dizione_npz_in_place.py" "$out/src/dizione"   # phon.cpp reads the model in place (parse_npz_view)

arch="$(uname -m)"
cpu=""
case "$arch" in aarch64|arm64) [ "$(uname -s)" = Linux ] && cpu="-mcpu=cortex-a72" ;; esac
common="-O3 -ffp-contract=off -fno-fast-math $cpu -D_DEFAULT_SOURCE -I$asr/include -I$asr -I$tv -I$ve/firmware/main -I$out/src/dizione"
ldx="-lm -lpthread"
[ "${STATIC:-0}" = 1 ] && ldx="-static $ldx"

obj="$out/obj"
rm -rf "$obj"; mkdir -p "$obj"
for f in "$asr"/tinyasr.c "$asr"/kernels.c "$asr"/tinyasr_lm.c "$asr"/tasr_nemo.c "$tv"/tv.c "$tv"/tv_dsp.c; do
  cc -std=c11 $common -w -c "$f" -o "$obj/$(basename "${f%.c}").o"
done
for f in "$out"/src/dizione/*.cpp "$ve/firmware/main/phon.cpp"; do
  c++ -std=gnu++17 $common -w -c "$f" -o "$obj/$(basename "${f%.cpp}").o" &
done
wait
cc -std=c11 $common -Wall -c "$here/pi_voice_bench.c" -o "$obj/bench.o"
cc -std=c11 $common -Wall -c "$here/tv_kernels_fast.c" -o "$obj/k_fast.o"
cc -std=c11 $common -w -c "$tv/tv_kernels_ref.c" -o "$obj/k_ref.o"
cc -std=c11 $common -DTV_REF_KERNELS -Wall -c "$here/pi_voice_bench.c" -o "$obj/bench_ref.o"
libs=$(ls "$obj"/*.o | grep -v -E '/(bench|bench_ref|k_fast|k_ref)\.o$')
c++ -o "$out/pi_voice_bench" "$obj/bench.o" "$obj/k_fast.o" $libs $ldx
c++ -o "$out/pi_voice_bench_ref" "$obj/bench_ref.o" "$obj/k_ref.o" $libs $ldx
echo "built $out/pi_voice_bench and pi_voice_bench_ref ($arch${cpu:+, $cpu})"
