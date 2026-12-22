#!/usr/bin/env bash
# Builds fur-face: the simulator's plush face over the fur panel. It patches a
# temporary copy of plush_face.cpp to take its fur from the panel.
#   ./build.sh OUTDIR   then   OUTDIR/fur-face OUTDIR
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; toy="$here/../../../toy"; out="${1:?where to build}"
mkdir -p "$out"
line='                c = fur * (0.6f + 0.48f * diffuse + grain);'
grep -qF "$line" "$toy/core/src/plush_face.cpp" || { echo "plush_face.cpp changed: find a new place for the hook" >&2; exit 1; }
{ echo '#include <cstdint>'; echo 'extern const uint16_t* furlabCoat;'
  sed "s|^$(printf '%s' "$line" | sed 's/[*.]/\\&/g')|                if (furlabCoat) { const uint16_t v = furlabCoat[y * w + x]; c = {(v >> 11) / 31.0f, (v >> 5 \& 63) / 63.0f, (v \& 31) / 31.0f}; (void)diffuse; (void)grain; }\n                else c = fur * (0.6f + 0.48f * diffuse + grain);|" "$toy/core/src/plush_face.cpp"
} > "$out/plush_face_fur.cpp"
grep -q 'if (furlabCoat)' "$out/plush_face_fur.cpp"
"${CXX:-g++}" -O2 -std=c++17 -I"$here" -I"$toy/core/include" -I"$toy/hal/include" "$here/fur_face.cpp" "$out/plush_face_fur.cpp" -o "$out/fur-face"
