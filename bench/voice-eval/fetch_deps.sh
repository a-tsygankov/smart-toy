#!/usr/bin/env bash
# Fetch the pinned third-party engines and models for the on-device voice evaluation.
# Nothing fetched here is committed: third_party/, models/ and the generated components are git-ignored.
#
#   Oído (speech-to-text)      lokutor-ai/oido              code GPLv3, models CC BY-NC-SA 4.0 (non-commercial)
#   tiny-voca (text-to-speech) ngxson/tiny-voca-esp32s3     Apache-2.0: engine, ESP32-S3 kernels, dizione phonemizer
#                              HF ngxson/tiny-voca-esp32s3  model Apache-2.0, lexicon CMUdict (BSD-style), homographs Apache-2.0
# The earlier sanoTTS + espeak-ng voice (see README) is no longer built; patches/sanotts_split_arena.py is kept for reference.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
tp="$here/third_party"
models="$here/models"
comp="$here/firmware/components"

OIDO_COMMIT=c8d60325ba8bffd4bad65a9ac63c713ee64d1aae      # v2.0.0+ (2026-11-12)
TV_COMMIT=272c24d6842925e659009912ba405b3bc7fb0fa2        # 2026-11-17
TV_HF_REV=40b9e14bbd88497addf431e078231e96500e81e7        # HF ngxson/tiny-voca-esp32s3, 2026-11-17
TOP_WORDS=${TOP_WORDS:-5000}                              # frequent words kept in the trimmed lexicon (flash budget)

clone() {  # url dir commit
  if [ ! -d "$2/.git" ]; then git clone -q --filter=blob:none "$1" "$2"; fi
  git -C "$2" fetch -q --depth 1 origin "$3" 2>/dev/null || true
  git -C "$2" checkout -q "$3"
}
mkdir -p "$tp" "$models" "$comp"
clone https://github.com/lokutor-ai/oido.git "$tp/oido" "$OIDO_COMMIT"
clone https://github.com/ngxson/tiny-voca-esp32s3.git "$tp/tiny-voca" "$TV_COMMIT"
for f in tvoca.bin phonemizer.bin; do
  [ -f "$models/$f" ] || curl -fsSL -o "$models/$f" "https://huggingface.co/ngxson/tiny-voca-esp32s3/resolve/$TV_HF_REV/$f"
done

# ---- models (verified by SHA-256)
cp "$tp/oido/models/oido_v2a.tnm" "$tp/oido/models/oido_v2b.tnm" "$tp/oido/models/oido_v2.tlm" "$models/"
(cd "$models" && shasum -a 256 -c - <<'EOF'
401db1f5e7789cef76c2953c108778539eb668aef9524e82bff7ea3e265c07ef  oido_v2a.tnm
9e8b40913f532fb44b716a1f882f38b3b21e220713e417899aba32ace8c35066  oido_v2b.tnm
8329a4c94992653f6d1592be1d7747f2d3009473767d0d25c81c17a72af91283  oido_v2.tlm
c09db3a800cfc1c1a966908f131dc2c0dd908fe418d341bc6986cb2d9518d769  tvoca.bin
4a7b6da12506e902295e7509a1962d97cf3163ab17b46c46dea031524d680573  phonemizer.bin
EOF
)

# ---- components
rm -rf "$comp/tinyasr" "$comp/sanotts" "$comp/espeak-ng"
cp -R "$tp/oido/esp32/components/tinyasr" "$comp/tinyasr"

tv="$comp/tinyvoca"
rm -rf "$tv" "$here/firmware/espeak-data" "$here/firmware/main/cp_id_table.h"
mkdir -p "$tv/dizione"
cp "$tp/tiny-voca/engine/"{tv.c,tv_dsp.c,tv.h,tv_kernels.h} "$tp/tiny-voca/firmware/main/"{tv_kernels_s3.c,kernels_s3.S} "$tv/"
cp "$tp/tiny-voca/third_party/dizione/"*.{cpp,h,inc} "$tp/tiny-voca/third_party/dizione/LICENSE" "$tv/dizione/"
python3 "$here/patches/dizione_npz_in_place.py" "$tv/dizione"
python3 - "$tv/tv_kernels_s3.c" <<'EOF'
import sys
p = sys.argv[1]; s = open(p).read()
old = "    if (!p) p = heap_caps_aligned_alloc(16, n + 64, MALLOC_CAP_8BIT);\n"
if old in s:   # PSRAM only: internal SRAM is needed by the display, codecs and kernel tables
    open(p, "w").write(s.replace(old, "", 1)); print("tv_alloc: PSRAM only")
EOF
cat > "$tv/CMakeLists.txt" <<'EOF'
file(GLOB DIZIONE_SRCS "${CMAKE_CURRENT_LIST_DIR}/dizione/*.cpp")
idf_component_register(SRCS "tv.c" "tv_dsp.c" "tv_kernels_s3.c" "kernels_s3.S" ${DIZIONE_SRCS}
                       INCLUDE_DIRS "." "dizione"
                       PRIV_REQUIRES esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -Wno-unused-parameter -Wno-format-truncation)
set_source_files_properties(${DIZIONE_SRCS} PROPERTIES COMPILE_OPTIONS "-std=gnu++17;-Wno-error;-Wno-unused-variable;-Wno-missing-field-initializers")
EOF

# ---- phonemizer image: trimmed lexicon (same phonemes for every word of the full one), arrays aligned for in-place reads
[ -f "$models/lexicon_top$TOP_WORDS.tsv" ] || TOP_WORDS=$TOP_WORDS "$here/tools/host/trim_lexicon.sh" "$models/phonemizer.bin" "$models/lexicon_top$TOP_WORDS.tsv"
python3 "$here/tools/build_phonemizer.py" "$models/phonemizer.bin" "$models/lexicon_top$TOP_WORDS.tsv" "$models/phonemizer_trim.bin"
echo "deps ready"
