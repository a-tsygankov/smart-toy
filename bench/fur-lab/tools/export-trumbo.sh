#!/usr/bin/env bash
# Writes page/trumbo.js: Trumbo's mesh, fur lengths and a few motion clips for
# the WebGL page. It patches a temporary copy of companion3d.hpp so that the
# posed bones can be read; the production header is not changed.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
shared="$here/../../toy/backends/shared"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
cp "$shared/trumbo_mesh.hpp" "$tmp/"
mark='  // A soft fold from each corner of the mouth over the cheek.'
grep -qF "$mark" "$shared/companion3d.hpp" || { echo "companion3d.hpp changed: find a new place for the hook" >&2; exit 1; }
sed -e 's/^private:$/public:/' \
    -e "s|^$mark|  std::copy(world.begin(),world.end(),lastWorld.begin());lastEar[0]=ear[0];lastEar[1]=ear[1];lastPlace={wide,tall,rise,shift,hop,stand};\n&|" \
    -e 's|^ struct State {|&|' \
    -e 's|^ std::vector<Fiber> fibers;|&\n struct Placed{float wide,tall,rise,shift,hop,stand;};|' \
    -e 's|^ std::vector<V> partAt;| std::array<Frame,trumbo_rig::boneCount> lastWorld;std::array<EarPose,2> lastEar;Placed lastPlace{};\n&|' \
    "$shared/companion3d.hpp" > "$tmp/companion3d.hpp"
"${CXX:-g++}" -O2 -std=c++17 -I"$tmp" "$here/tools/export_trumbo.cpp" -o "$tmp/export"
mkdir -p "$here/page"
"$tmp/export" > "$here/page/trumbo.js"
ls -l "$here/page/trumbo.js"
