#!/usr/bin/env python3
"""Decode the sounds the game uses to 32 kHz 16-bit mono for the Wii.

  python3 -I tools/build_sounds.py original/Nv2.swf build/data/sounds.bin

Needs ffmpeg. Layout (big-endian): count, then id, offset, bytes for each, then
the samples; every sound starts and ends on a 32-byte boundary.
"""
import os, struct, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_art, extract

RATE = 32000


def main(swf, path):
    art = build_art.Art(swf)
    gold = art.names["asset_sfx_gold"]
    ids = {gold}
    for n, c in art.names.items():
        if n.startswith(("asset_gfx_", "asset_sfx_")) and art.chars.get(c, (0,))[0] == 39:
            ids |= {s for _, s in build_art.timeline(art.chars[c][1])[2]}
    mp3 = {build_art.U16(t): t[9:] for c, t in extract.tags(extract.read_swf(swf)) if c == 14 and t[2] >> 4 == 2}
    pcm = {}
    for i in sorted(ids & set(mp3)):
        r = subprocess.run(["ffmpeg", "-v", "error", "-f", "mp3", "-i", "pipe:0", "-ac", "1", "-ar", str(RATE), "-f", "s16be", "pipe:1"],
                           input=mp3[i], stdout=subprocess.PIPE, check=True)
        pcm[i] = r.stdout + b"\0" * (-len(r.stdout) % 32)
    at = 4 + 12 * len(pcm)
    at += -at % 32
    head, body = struct.pack(">HH", len(pcm), gold), b""
    for i, d in pcm.items():
        head += struct.pack(">III", i, at + len(body), len(d))
        body += d
    head += b"\0" * (-len(head) % 32)
    open(path, "wb").write(head + body)
    print("sounds: %d, %d KB" % (len(pcm), len(head + body) // 1024))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
