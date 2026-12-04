#!/usr/bin/env bash
# Trim tiny-voca's 3.4 MB lexicon so the phonemizer fits in flash next to the recognizer, without changing any output.
#   TOP_WORDS=5000 tools/host/trim_lexicon.sh UPSTREAM_phonemizer.bin OUT.tsv
# 1. drop every entry the unknown-word model already pronounces the same way (about 94 % of them);
# 2. put back the TOP_WORDS most frequent English words (wordfreq), so common words skip the slower model on the chip;
# 3. verify against the full lexicon: every one of its 125k words, plus the sentences in lexicon_sents.txt, must give the
#    same phonemes and stress; entries are restored until that holds. About 20 minutes on a laptop.
# Needs a C++20 compiler and Python with `wordfreq` (uv is used when present).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; root="$here/../.."
src=$1; out=$2; top=${TOP_WORDS:-5000}
dz="$root/third_party/tiny-voca/third_party/dizione"
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
python3 - "$src" "$work/data" <<'PY'
import os, struct, sys
b = open(sys.argv[1], "rb").read(); os.makedirs(sys.argv[2], exist_ok=True)
for i in range(struct.unpack_from("<I", b, 8)[0]):
    o = 16 + 96 * i; name = b[o:o + 64].split(b"\0")[0].decode(); off, nb = struct.unpack_from("<II", b, o + 88)
    open(os.path.join(sys.argv[2], name), "wb").write(b[off:off + nb])
PY
for f in "$dz"/*.cpp; do c++ -O2 -std=c++20 -I"$dz" -c "$f" -o "$work/$(basename "$f" .cpp).o" & done; wait
c++ -O2 -std=c++20 -I"$dz" -o "$work/trim" "$here/trim_lexicon.cpp" "$work"/*.o
c++ -O2 -std=c++20 -I"$dz" -o "$work/verify" "$here/verify_lexicon.cpp" "$work"/*.o
"$work/trim" "$work/data" "$work/trimmed.tsv"
py=(python3); command -v uv > /dev/null && py=(uv run -q --with wordfreq python3)
"${py[@]}" - "$work/data/lexicon.tsv" "$work/trimmed.tsv" "$top" "$work/cand.tsv" <<'PY'
import sys
from wordfreq import top_n_list
full = [l for l in open(sys.argv[1], encoding="utf-8").read().split("\n") if l]
keep = set(l for l in open(sys.argv[2], encoding="utf-8").read().split("\n") if l)
words = {l.split("\t")[0]: l for l in full}
for w in top_n_list("en", int(sys.argv[3])):
    if w in words: keep.add(words[w])
open(sys.argv[4], "w", encoding="utf-8").write("\n".join(l for l in full if l in keep) + "\n")
PY
"$work/verify" "$work/data" "$work/cand.tsv" "$out" "$here/lexicon_sents.txt" "$here/lexicon_words.txt"
echo "$out: $(wc -c < "$out") bytes"
