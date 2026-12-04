#!/usr/bin/env python3
"""Let dizione (tiny-voca's phonemizer) read its unknown-word model in place.

Upstream copies g2p.npz into a std::string and then every array into a std::vector<float>: about 3.6 MB of PSRAM at
boot and 1.8 MB for good. parse_npz_view() reads a 4-byte aligned array straight from the memory it is given (here
the memory-mapped flash partition) and copies only misaligned ones. The model's arithmetic is unchanged.

  dizione_npz_in_place.py DIZIONE_DIR      (idempotent)
"""
import os, sys

d = sys.argv[1]


def patch(name, pairs):
    p = os.path.join(d, name)
    s = open(p, encoding="utf-8").read()
    if "npz_in_place" in s:
        return
    for old, new in pairs:
        if old not in s:
            sys.exit(f"{name}: pattern not found: {old[:60]!r}")
        s = s.replace(old, new, 1)
    open(p, "w", encoding="utf-8").write(s)


patch("g2p.h", [(
    "    std::vector<float> values;          // row-major\n",
    "    struct Values {                     // row-major; npz_in_place: owned, or a view of the mapped archive\n"
    "        std::vector<float> own;\n"
    "        const float * view = nullptr;\n"
    "        size_t n = 0;\n"
    "        size_t size() const { return view ? n : own.size(); }\n"
    "        const float & operator[](size_t i) const { return view ? view[i] : own[i]; }\n"
    "        float & operator[](size_t i) { return own[i]; }\n"
    "        void resize(size_t k) { own.resize(k); }\n"
    "    } values;\n")])

patch("dizione.h", [(
    "Tensors parse_npz(const std::string & bytes);\n",
    "Tensors parse_npz(const std::string & bytes);\n"
    "// npz_in_place: the same, but 4-byte aligned arrays stay in `bytes`, which must outlive the phonemizer.\n"
    "Tensors parse_npz_view(std::string_view bytes);\n")])

patch("data.cpp", [
    ("uint32_t u16(const std::string & bytes, size_t at)", "uint32_t u16(std::string_view bytes, size_t at)"),
    ("uint32_t u32(const std::string & bytes, size_t at)", "uint32_t u32(std::string_view bytes, size_t at)"),
    ("Tensor npy(const std::string & bytes, size_t start, size_t size, const std::string & name) {",
     "Tensor npy(std::string_view bytes, size_t start, size_t size, const std::string & name, bool in_place) {"),
    ("    const std::string header = bytes.substr(header_start, header_size);",
     "    const std::string header(bytes.substr(header_start, header_size));"),
    ("    tensor.values.resize(count);\n",
     "    if (in_place && reinterpret_cast<uintptr_t>(bytes.data() + data) % 4 == 0) {   // npz_in_place\n"
     "        tensor.values.view = reinterpret_cast<const float *>(bytes.data() + data);\n"
     "        tensor.values.n = count;\n"
     "        return tensor;\n"
     "    }\n"
     "    tensor.values.resize(count);\n"),
    ("Tensors npz(const std::string & bytes) {", "Tensors npz(std::string_view bytes, bool in_place) {"),
    ("        std::string name = bytes.substr(at + 46, name_size);", "        std::string name(bytes.substr(at + 46, name_size));"),
    ("        out.emplace(name, npy(bytes, start, size, name));", "        out.emplace(name, npy(bytes, start, size, name, in_place));"),
    ("Tensors parse_npz(const std::string & bytes) { return npz(bytes); }",
     "Tensors parse_npz(const std::string & bytes) { return npz(bytes, false); }\n"
     "Tensors parse_npz_view(std::string_view bytes) { return npz(bytes, true); }"),
    ("        data.g2p_weights = npz(archive);", "        data.g2p_weights = npz(archive, false);"),
])
print("dizione: npz in place")
