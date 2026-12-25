#!/usr/bin/env python3
"""Turn N v2.0's vector art into triangles the Wii can draw.

  python3 -I tools/build_art.py original/Nv2.swf build/data/art.bin

Every timeline frame becomes a list of placed shapes; every shape (morphs are
sampled at the ratios actually used) becomes coloured triangles plus strokes.
Strokes stay lines, because Flash never draws them thinner than a pixel, which
depends on the scale at draw time. src/core/art.cpp reads the result.
"""
import math, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import extract

U16 = lambda t, p=0: struct.unpack_from("<H", t, p)[0]
IDENT = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)          # a b c d tx ty: x' = a*x + c*y + tx


class Bits:
    def __init__(s, b, p=0):
        s.b, s.p = b, p * 8

    def u(s, n):
        v = 0
        for _ in range(n):
            v = v << 1 | (s.b[s.p >> 3] >> (7 - (s.p & 7)) & 1)
            s.p += 1
        return v

    def s(s_, n):
        v = s_.u(n)
        return v - (1 << n) if n and v >> (n - 1) else v

    def align(s):
        s.p = (s.p + 7) & ~7

    def byte(s, n=1):
        s.align()
        v = int.from_bytes(s.b[s.p >> 3:(s.p >> 3) + n], "little")
        s.p += 8 * n
        return v

    def rect(s):
        s.align()
        n = s.u(5)
        r = [s.s(n) for _ in range(4)]
        s.align()
        return r

    def matrix(s):
        s.align()
        a = d = 1.0
        b = c = 0.0
        if s.u(1):
            n = s.u(5)
            a, d = s.s(n) / 65536, s.s(n) / 65536
        if s.u(1):
            n = s.u(5)
            b, c = s.s(n) / 65536, s.s(n) / 65536
        n = s.u(5)
        tx, ty = s.s(n) / 20, s.s(n) / 20
        s.align()
        return (a, b, c, d, tx, ty)

    def rgba(s, alpha):
        c = [s.byte() for _ in range(4 if alpha else 3)]
        return tuple(c) if alpha else (*c, 255)


def fill_style(b, ver, morph):
    """Returns colour, or (start, end) colours for morphs. Gradients average."""
    alpha = morph or ver >= 3
    k = b.byte()
    if k == 0:
        return (b.rgba(1), b.rgba(1)) if morph else b.rgba(alpha)
    if k in (0x10, 0x12, 0x13):
        b.matrix()
        if morph:
            b.matrix()
        n = b.byte() & 15
        ca, cb = [], []
        for _ in range(n):
            b.byte(); ca.append(b.rgba(alpha))
            if morph:
                b.byte(); cb.append(b.rgba(1))
        if k == 0x13:
            b.byte(2)
        WARN.add("gradient averaged")
        avg = lambda cs: tuple(sum(c[i] for c in cs) // len(cs) for i in range(4))
        return (avg(ca), avg(cb)) if morph else avg(ca)
    if k in (0x40, 0x41, 0x42, 0x43):
        b.byte(2); b.matrix()
        if morph:
            b.matrix()
        WARN.add("bitmap fill dropped")
        return ((0,) * 4,) * 2 if morph else (0,) * 4
    raise ValueError("fill type %d" % k)


def line_style(b, ver, morph):
    w = b.byte(2) / 20
    w2 = b.byte(2) / 20 if morph else w
    if ver >= 4:
        b.align()
        b.u(2); join = b.u(2); has_fill = b.u(1); b.u(11)
        if join == 2:
            b.byte(2)
        if has_fill:
            c = fill_style(b, ver, morph)
            return (w, w2, c)
    c = (b.rgba(1), b.rgba(1)) if morph else b.rgba(ver >= 3)
    return (w, w2, c)


def styles(b, ver, morph):
    out = []
    for fn in (fill_style, line_style):
        n = b.byte()
        if n == 255:
            n = b.byte(2)
        out.append([fn(b, ver, morph) for _ in range(n)])
    return out


def records(b, ver, sty, morph=False):
    """Yields layers: (fills, lines, edges); edge = (f0, f1, line, x0,y0,cx,cy,x1,y1)."""
    fb, lb = b.u(4), b.u(4)
    x = y = f0 = f1 = ln = 0
    edges, layers = [], []
    while True:
        if b.u(1):
            if b.u(1):                                   # straight
                n = b.u(4) + 2
                dx = dy = 0
                if b.u(1):
                    dx, dy = b.s(n), b.s(n)
                elif b.u(1):
                    dy = b.s(n)
                else:
                    dx = b.s(n)
                e = (x, y, None, None, x + dx, y + dy)
            else:
                n = b.u(4) + 2
                cx, cy = x + b.s(n), y + b.s(n)
                ax, ay = cx + b.s(n), cy + b.s(n)
                e = (x, y, cx, cy, ax, ay)
            x, y = e[4], e[5]
            edges.append((f0, f1, ln) + e)
        else:
            f = b.u(5)
            if f == 0:
                break
            if f & 1:
                n = b.u(5)
                x, y = b.s(n), b.s(n)
            if f & 2: f0 = b.u(fb)
            if f & 4: f1 = b.u(fb)
            if f & 8: ln = b.u(lb)
            if f & 16:
                layers.append((sty[0], sty[1], edges))
                edges = []
                sty = styles(b, ver, morph)
                fb, lb = b.u(4), b.u(4)
                f0 = f1 = ln = 0
    layers.append((sty[0], sty[1], edges))
    return layers


def flatten(e, tol):
    """Points after the first, in pixels."""
    x0, y0, cx, cy, x1, y1 = [None if v is None else v / 20 for v in e]
    if cx is None:
        return [(x1, y1)]
    dev = math.hypot(x0 - 2 * cx + x1, y0 - 2 * cy + y1) / 4
    n = max(1, min(16, math.ceil(math.sqrt(dev / tol))))
    out = []
    for i in range(1, n):
        t = i / n
        out.append(((1 - t) ** 2 * x0 + 2 * t * (1 - t) * cx + t * t * x1,
                    (1 - t) ** 2 * y0 + 2 * t * (1 - t) * cy + t * t * y1))
    return out + [(x1, y1)]


def area(p):
    return sum(p[i - 1][0] * p[i][1] - p[i][0] * p[i - 1][1] for i in range(len(p))) / 2


def inside(pt, poly):
    r, (x, y) = False, pt
    for i in range(len(poly)):
        (ax, ay), (bx, by) = poly[i - 1], poly[i]
        if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
            r = not r
    return r


cross = lambda a, b, c: (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def earclip(p):
    """p counter-clockwise in the sense area(p) > 0."""
    p, tris = list(p), []
    while len(p) > 3:
        best = None
        for i in range(len(p)):
            a, b, c = p[i - 1], p[i], p[(i + 1) % len(p)]
            k = cross(a, b, c)
            if k < -1e-9:
                continue
            if k > 1e-9 and any(q not in (a, b, c) and cross(a, b, q) >= 0 and cross(b, c, q) >= 0 and cross(c, a, q) >= 0 for q in p):
                continue
            if k <= 1e-9:                     # flat corner: just drop it
                best = (2, i, None)
                break
            m = max((a[0]-b[0])**2+(a[1]-b[1])**2, (c[0]-b[0])**2+(c[1]-b[1])**2, (a[0]-c[0])**2+(a[1]-c[1])**2)
            if best is None or k / m > best[0]:
                best = (k / m, i, (a, b, c))  # fattest ear first: fewer slivers
        if best is None:
            WARN.add("ear clipping stuck")
            return tris
        if best[2]:
            tris.append(best[2])
        del p[best[1]]
    if len(p) == 3 and cross(*p) > 1e-9:
        tris.append(tuple(p))
    return tris


def bridge(outer, hole):
    """Joins a hole (opposite winding) to its outline with the shortest clear cut."""
    def clear(a, b):
        for ring in (outer, hole):
            for i in range(len(ring)):
                c, d = ring[i - 1], ring[i]
                if a in (c, d) or b in (c, d):
                    continue
                if (cross(a, b, c) > 0) != (cross(a, b, d) > 0) and (cross(c, d, a) > 0) != (cross(c, d, b) > 0):
                    return False
        return True
    pairs = sorted(((a[0]-b[0])**2+(a[1]-b[1])**2, i, j) for i, a in enumerate(outer) for j, b in enumerate(hole))
    for _, i, j in pairs:
        if clear(outer[i], hole[j]):
            return outer[:i + 1] + hole[j:] + hole[:j + 1] + outer[i:]
    WARN.add("hole without bridge")
    return outer


def triangulate(edges):
    """edges: list of point chains [p0..pn], directed with the fill on one side."""
    starts = {}
    for i, c in enumerate(edges):
        starts.setdefault(c[0], []).append(i)
    loops, used = [], set()
    for i in range(len(edges)):
        if i in used:
            continue
        loop, j = [], i
        while True:
            used.add(j)
            loop += edges[j][:-1]
            end = edges[j][-1]
            if end == edges[i][0]:
                break
            nxt = [k for k in starts.get(end, []) if k not in used]
            if not nxt:
                WARN.add("open outline")
                break
            j = nxt[0]
        if len(loop) > 2 and abs(area(loop)) > 1e-6:
            loops.append(loop)
    if not loops:
        return []
    if area(max(loops, key=lambda l: abs(area(l)))) < 0:
        loops = [l[::-1] for l in loops]
    outers = [l for l in loops if area(l) > 0]
    holes = {i: [] for i in range(len(outers))}
    for h in (l for l in loops if area(l) < 0):
        mid = ((h[0][0] + h[1][0]) / 2, (h[0][1] + h[1][1]) / 2)
        own = [i for i in range(len(outers)) if inside(mid, outers[i])]
        if own:
            holes[min(own, key=lambda i: area(outers[i]))].append(h)
    tris = []
    for i, o in enumerate(outers):
        for h in sorted(holes[i], key=lambda h: min(p[0] for p in h)):
            o = bridge(o, h)
        t = earclip(o)
        want, got = area(o), sum(cross(*x) for x in t) / 2
        if abs(want - got) > 0.01 * want + 1e-3:
            WARN.add("area off")
        tris += t
    return tris


def tessellate(layers, tol):
    tris, lines = [], []
    for fills, strokes, edges in layers:
        for s, colour in enumerate(fills, 1):
            chains = []
            for f0, f1, _, *e in edges:
                if (f0 == s) == (f1 == s):
                    continue
                pts = [(e[0] / 20, e[1] / 20)] + flatten(e, tol)
                chains.append(pts if f1 == s else pts[::-1])
            if colour[3]:
                tris += [(t, colour) for t in triangulate(chains)]
        for s, (w, _, colour) in enumerate(strokes, 1):
            for _, _, l, *e in edges:
                if l == s and colour[3]:
                    pts = [(e[0] / 20, e[1] / 20)] + flatten(e, tol)
                    lines += [(a, b, w, colour) for a, b in zip(pts, pts[1:]) if a != b]
    return tris, lines


def parse_shape(code, t):
    ver = {2: 1, 22: 2, 32: 3, 83: 4}[code]
    b = Bits(t, 2)
    b.rect()
    if ver == 4:
        b.rect(); b.byte()
    sty = styles(b, ver, False)
    b.align()
    return records(b, ver, sty)


def parse_morph(code, t):
    ver = 4 if code == 84 else 3
    b = Bits(t, 2)
    b.rect(); b.rect()
    if ver == 4:
        b.rect(); b.rect(); b.byte()
    off = b.byte(4)
    end = (b.p >> 3) + off
    sty = styles(b, ver, True)
    b.align()
    a = records(b, ver, sty, True)
    z = records(Bits(t, end), ver, ([], []), True)
    return a, z


def morph_at(m, ratio):
    r = ratio / 65535
    (la,), (lz,) = m
    fills, strokes, ea = la
    ez = lz[2]
    if len(ea) != len(ez):
        raise ValueError("morph edges differ")
    mix = lambda p, q: p + (q - p) * r
    col = lambda c: tuple(round(mix(*v)) for v in zip(*c))
    out = []
    for p, q in zip(ea, ez):
        a, z = list(p[3:]), list(q[3:])
        if (a[2] is None) != (z[2] is None):
            for e in (a, z):
                if e[2] is None:
                    e[2], e[3] = (e[0] + e[4]) / 2, (e[1] + e[5]) / 2
        out.append(p[:3] + tuple(None if u is None else mix(u, v) for u, v in zip(a, z)))
    # Interpolated ends must stay bit-equal so outlines still join up.
    out = [e[:3] + tuple(None if v is None else round(v, 3) for v in e[3:]) for e in out]
    return [([col(c) for c in fills], [(mix(w, w2), 0, col(c)) for w, w2, c in strokes], out)]


def subtags(t, p=4):
    while p + 2 <= len(t):
        h = U16(t, p)
        p += 2
        c, n = h >> 6, h & 63
        if n == 63:
            n, = struct.unpack_from("<I", t, p)
            p += 4
        yield c, t[p:p + n]
        p += n


def cxform(b):
    b.align()
    add, mul, n = b.u(1), b.u(1), b.u(4)
    m = [b.s(n) / 256 for _ in range(4)] if mul else [1.0] * 4
    a = [b.s(n) for _ in range(4)] if add else [0] * 4
    if m[:3] != [1.0] * 3 or a != [0] * 4:
        WARN.add("colour transform reduced to alpha")
    b.align()
    return m[3]


def timeline(t):
    """Frames as {depth: (char, matrix, alpha, ratio, name)}, plus labels and sounds."""
    disp, frames, labels, sounds = {}, [], {}, []
    for c, s in subtags(t):
        if c == 1:
            frames.append(dict(disp))
        elif c == 43:
            labels[s[:s.index(b"\0")].decode()] = len(frames)
        elif c == 28:
            disp.pop(U16(s), None)
        elif c == 15:
            sounds.append((len(frames), U16(s)))
        elif c in (26, 70):
            f, p, f3 = s[0], 1, 0
            if c == 70:
                f3, p = s[1], 2
            depth = U16(s, p)
            p += 2
            ch, m, al, ra, nm = disp.get(depth, (0, IDENT, 1.0, 0, ""))
            if not f & 1:
                m, al, ra, nm = IDENT, 1.0, 0, ""
            if f & 2:
                ch = U16(s, p)
                p += 2
            b = Bits(s, p)
            if f & 4: m = b.matrix()
            if f & 8: al = cxform(b)
            if f & 16: ra = b.byte(2)
            if f & 32:
                q = b.p >> 3
                nm = s[q:s.index(b"\0", q)].decode()
            if f & 64: WARN.add("mask ignored")
            disp[depth] = (ch, m, al, ra, nm)
    return frames, labels, sounds


def mul(p, m):
    a, b, c, d, x, y = m
    A, B, C, D, X, Y = p
    return (A*a + C*b, B*a + D*b, A*c + C*d, B*c + D*d, A*x + C*y + X, B*x + D*y + Y)


class Art:
    def __init__(s, swf):
        s.chars, s.names, s.cache, s.shapes, s.fonts = {}, {}, {}, [], {}
        for c, t in extract.tags(extract.read_swf(swf)):
            if c in (2, 22, 32, 83, 46, 84, 39):
                s.chars[U16(t)] = (c, t)
            elif c == 75:
                s.fonts[U16(t)] = t
            elif c == 76:
                p = 2
                for _ in range(U16(t)):
                    e = t.index(b"\0", p + 2)
                    s.names[t[p + 2:e].decode()] = U16(t, p)
                    p = e + 1

    def shape(s, cid, ratio, tol):
        c, t = s.chars[cid]
        key = (cid, ratio if c in (46, 84) else 0, tol)
        if key not in s.cache:
            layers = morph_at(parse_morph(c, t), ratio) if c in (46, 84) else parse_shape(c, t)
            s.cache[key] = len(s.shapes)
            s.shapes.append(tessellate(layers, tol))
        return s.cache[key]

    def font(s, cid):
        """Printable ASCII of a DefineFont3, scaled to 1 unit per em."""
        t = s.fonts[cid]
        fl, p = t[2], 5 + t[4]
        n = U16(t, p)
        p += 2
        wide = 4 if fl & 8 else 2
        off = [int.from_bytes(t[p + i * wide:p + i * wide + wide], "little") for i in range(n + 1)]
        codes = [U16(t, p + off[n] + 2 * i) for i in range(n)]
        q = p + off[n] + 2 * n
        adv = [struct.unpack_from("<h", t, q + 6 + 2 * i)[0] for i in range(n)] if fl & 128 else [0] * n
        out = {}
        for i, c in enumerate(codes):
            if not 32 <= c < 127:
                continue
            layers = records(Bits(t, p + off[i]), 1, ([(255,) * 4], []))
            tris, _ = tessellate(layers, 4)
            out[c] = (len(s.shapes), adv[i] / 20480)
            s.shapes.append(([(tuple((x / 1024, y / 1024) for x, y in tri), col) for tri, col in tris], []))
        return out

    def flat(s, disp, tol, m=IDENT, al=1.0):
        out = []
        for depth in sorted(disp):
            cid, m2, a2, ra, _ = disp[depth]
            if cid not in s.chars:
                WARN.add("character %d skipped" % cid)
                continue
            m3 = mul(m, m2)
            if s.chars[cid][0] == 39:
                f = timeline(s.chars[cid][1])[0]
                out += s.flat(f[0], tol, m3, al * a2) if f else []
            else:
                out.append((s.shape(cid, ra, tol), m3, al * a2))
        return out


POSE = ("shoulder", "pelvis", "handR", "handL", "footR", "footL")
WARN = set()


def main(swf, path):
    art = Art(swf)
    art.names["asset_gfx_timebar"] = art.names["assets_fla.TimeBar_33"]
    syms = sorted(n for n in art.names if n.startswith(("asset_gfx_", "asset_sfx_")) and art.chars.get(art.names[n], (0,))[0] == 39)
    body = bytearray()
    for n in syms:
        frames, labels, sounds = timeline(art.chars[art.names[n]][1])
        small = n.startswith(("asset_gfx_fx", "asset_gfx_ninja", "asset_gfx_ragdoll"))
        name = (n[len("asset_gfx_"):] if "_gfx_" in n else n[len("asset_"):]).encode()
        body += struct.pack(">B", len(name)) + name
        body += struct.pack(">HB", len(frames), len(labels))
        for l, f in labels.items():
            body += struct.pack(">BH", len(l), f) + l.encode()
        for fr in frames:
            inst = art.flat({d: v for d, v in fr.items() if v[4] not in POSE}, 0.5 if small else 0.12)
            body += struct.pack(">H", len(inst))
            for sh, m, al in inst:
                body += struct.pack(">Hf6f", sh, al, *m)
        body += struct.pack(">B", len(sounds))
        for f, snd in sounds:
            body += struct.pack(">HH", f, snd)
        pose = [{v[4]: v[1][4:] for v in fr.values()} for fr in frames]
        has = n == "asset_gfx_ninja"
        body += struct.pack(">B", has)
        for p in pose if has else []:
            for k in POSE:
                body += struct.pack(">2f", *p.get(k, (0, 0)))
    glyphs = art.font(9)
    body += struct.pack(">H", len(glyphs))
    for code, (sh, adv) in sorted(glyphs.items()):
        body += struct.pack(">HHf", code, sh, adv)
    head = bytearray(b"NART") + struct.pack(">IH", 1, len(art.shapes))
    nt = nl = 0
    for tris, lines in art.shapes:
        nt += len(tris)
        nl += len(lines)
        head += struct.pack(">HH", len(tris), len(lines))
        for t, c in tris:
            head += struct.pack(">4B6f", *c, *t[0], *t[1], *t[2])
        for a, b, w, c in lines:
            head += struct.pack(">4B5f", *c, *a, *b, w)
    head += struct.pack(">H", len(syms))
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    open(path, "wb").write(head + body)
    print("art: %d symbols, %d shapes, %d triangles, %d strokes, %d KB%s" % (
        len(syms), len(art.shapes), nt, nl, len(head + body) // 1024, "; notes: " + ", ".join(sorted(WARN)) if WARN else ""))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
