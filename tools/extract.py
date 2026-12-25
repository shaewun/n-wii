#!/usr/bin/env python3
"""Pull N v2.0's level data, demo recordings and sounds out of your own copy of
Nv2.swf (or the Linux/Mac/PC download's SWF). Nothing extracted is committed.

  python3 -I tools/extract.py original/Nv2.swf build/data
"""
import os, struct, sys, zlib

MAX = 64 << 20


def read_swf(path):
    raw = open(path, "rb").read()
    if raw[:3] == b"FWS":
        return raw[8:]
    if raw[:3] != b"CWS":
        sys.exit("%s: not a Flash file this tool can read" % path)
    d = zlib.decompressobj()
    body = d.decompress(raw[8:], MAX)
    if d.unconsumed_tail:
        sys.exit("%s: unreasonably large" % path)
    return body


def tags(b):
    bits = b[0] >> 3
    p = (5 + bits * 4 + 7) // 8 + 4
    while p + 2 <= len(b):
        head, = struct.unpack_from("<H", b, p)
        p += 2
        code, n = head >> 6, head & 63
        if n == 63:
            n, = struct.unpack_from("<I", b, p)
            p += 4
        if code == 0 or p + n > len(b):
            return
        yield code, b[p:p + n]
        p += n


def main(swf, out):
    blobs, sounds, names = {}, {}, {}
    for code, t in tags(read_swf(swf)):
        if code == 87 and len(t) > 6:                      # DefineBinaryData
            blobs[struct.unpack_from("<H", t)[0]] = t[6:]
        elif code == 14 and len(t) > 9 and t[2] >> 4 == 2:  # DefineSound, MP3
            sounds[struct.unpack_from("<H", t)[0]] = t[9:]
        elif code == 76:                                   # SymbolClass
            p = 2
            for _ in range(struct.unpack_from("<H", t)[0]):
                cid, = struct.unpack_from("<H", t, p)
                e = t.index(b"\0", p + 2)
                names[cid] = t[p + 2:e].decode("utf-8", "replace")
                p = e + 1
    os.makedirs(os.path.join(out, "sounds"), exist_ok=True)
    want = {"StoreMetanetLevelData_Levels": "levels.bin", "StoreAttractModeReplays_Replays": "replays.bin"}
    found = set()
    for cid, blob in blobs.items():
        for key, name in want.items():
            if names.get(cid, "").endswith(key):
                open(os.path.join(out, name), "wb").write(blob)
                found.add(name)
    if len(found) != 2:
        sys.exit("level data not found: is this N v2.0?")
    for cid, mp3 in sounds.items():
        open(os.path.join(out, "sounds", "%d.mp3" % cid), "wb").write(mp3)
    print("extracted %s and %d sounds to %s" % (", ".join(sorted(found)), len(sounds), out))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
