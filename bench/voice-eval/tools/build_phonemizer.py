#!/usr/bin/env python3
"""Build the `phonemizer` partition image: tiny-voca's TVQ1 container with a trimmed lexicon and every array aligned.

  build_phonemizer.py UPSTREAM_phonemizer.bin LEXICON.tsv OUT.bin

- lexicon.tsv is replaced by LEXICON.tsv (see tools/host/trim_lexicon.sh: the full 3.4 MB list does not fit in flash
  next to the recognizer; the trimmed one gives the same phonemes for every word of the full list).
- g2p.npz is rewritten with each .npy payload 16-byte aligned, so patches/dizione_npz_in_place.py can read the
  unknown-word model straight from mapped flash. The arrays themselves are byte-for-byte unchanged.
- entries start on 16-byte boundaries, as in the upstream container.
"""
import struct, sys, zlib


def read_tvq1(path):
    b = open(path, "rb").read()
    assert b[:4] == b"TVQ1", "not a TVQ1 container"
    ver, count = struct.unpack_from("<II", b, 4)
    out = []
    for i in range(count):
        o = 16 + 96 * i
        name = b[o:o + 64].split(b"\0")[0].decode()
        dtype, ndim = struct.unpack_from("<II", b, o + 64)
        shape = struct.unpack_from("<4I", b, o + 72)
        off, nb = struct.unpack_from("<II", b, o + 88)
        out.append([name, dtype, ndim, list(shape), b[off:off + nb]])
    return ver, out


def npz_members(b):
    end = b.rfind(b"PK\x05\x06")
    n, = struct.unpack_from("<H", b, end + 10)
    at, = struct.unpack_from("<I", b, end + 16)
    out = []
    for _ in range(n):
        method, = struct.unpack_from("<H", b, at + 10)
        size, = struct.unpack_from("<I", b, at + 20)
        nl, el, cl = struct.unpack_from("<HHH", b, at + 28)
        loc, = struct.unpack_from("<I", b, at + 42)
        name = b[at + 46:at + 46 + nl]
        at += 46 + nl + el + cl
        assert method == 0, "compressed npz member"
        start = loc + 30 + struct.unpack_from("<H", b, loc + 26)[0] + struct.unpack_from("<H", b, loc + 28)[0]
        out.append((name, b[start:start + size]))
    return out


def npy_data_offset(npy):
    if npy[6] == 1:
        return 10 + struct.unpack_from("<H", npy, 8)[0]
    return 12 + struct.unpack_from("<I", npy, 8)[0]


def aligned_npz(b):
    """Stored ZIP whose .npy payloads start on 16-byte boundaries (padding goes in each local header's extra field)."""
    out, central = bytearray(), bytearray()
    members = npz_members(b)
    for name, data in members:
        crc = zlib.crc32(data) & 0xFFFFFFFF
        base = len(out) + 30 + len(name)
        pad = (-(base + 4 + npy_data_offset(data))) % 16      # 4 = the extra record's own header
        extra = struct.pack("<HH", 0xD935, pad) + b"\0" * pad  # 0xD935: alignment padding record
        local = len(out)
        out += struct.pack("<IHHHHHIIIHH", 0x04034B50, 20, 0, 0, 0, 0x21, crc, len(data), len(data), len(name), len(extra))
        out += name + extra + data
        central += struct.pack("<IHHHHHHIIIHHHHHII", 0x02014B50, 20, 20, 0, 0, 0, 0x21, crc, len(data), len(data),
                               len(name), 0, 0, 0, 0, 0, local) + name
    cd = len(out)
    out += central
    out += struct.pack("<IHHHHIIH", 0x06054B50, 0, 0, len(members), len(members), len(central), cd, 0)
    return bytes(out)


def write_tvq1(path, ver, entries):
    head = struct.pack("<4sIII", b"TVQ1", ver, len(entries), 0)
    off = (16 + 96 * len(entries) + 15) & ~15
    table, blobs = bytearray(), bytearray()
    for name, dtype, ndim, shape, data in entries:
        pos = off + len(blobs)
        table += name.encode().ljust(64, b"\0") + struct.pack("<II4III", dtype, ndim, *shape, pos, len(data))
        blobs += data + b"\0" * ((-len(data)) % 16)
    open(path, "wb").write(head + table + b"\0" * (off - 16 - len(table)) + blobs)


def main():
    src, lex, dst = sys.argv[1:4]
    ver, entries = read_tvq1(src)
    for e in entries:
        if e[0] == "lexicon.tsv":
            e[4] = open(lex, "rb").read()
        elif e[0] == "g2p.npz":
            e[4] = aligned_npz(e[4])
        e[3] = [len(e[4]), 1, 1, 1]
    write_tvq1(dst, ver, entries)
    # check: every array payload 16-byte aligned in the final image
    b = open(dst, "rb").read()
    _, out = read_tvq1(dst)
    npz = next(e for e in out if e[0] == "g2p.npz")
    base = b.find(npz[4])
    for name, data in npz_members(npz[4]):
        pos = npz[4].find(data) + base + npy_data_offset(data)
        assert pos % 16 == 0, (name, pos)
    print(f"{dst}: {len(b)} bytes, lexicon {len(open(lex, 'rb').read())} bytes, arrays 16-byte aligned")


main()
