#include "art.h"
#include <cmath>
#include <cstring>

namespace n {

Matrix Matrix::At(double x, double y, double r, double sx, double sy) {
    const float s = r == 0 ? 0.0f : float(std::sin(r)), c = r == 0 ? 1.0f : float(std::cos(r));
    return {float(sx) * c, float(sx) * s, -float(sy) * s, float(sy) * c, float(x), float(y)};
}

Matrix Matrix::operator*(const Matrix& m) const {
    return {a * m.a + c * m.b, b * m.a + d * m.b, a * m.c + c * m.d, b * m.c + d * m.d,
            a * m.tx + c * m.ty + tx, b * m.tx + d * m.ty + ty};
}

void Canvas::Triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c) {
    verts.push_back({x0, y0, c});
    verts.push_back({x1, y1, c});
    verts.push_back({x2, y2, c});
}

void Canvas::Rect(float x, float y, float w, float h, uint32_t c) {
    Triangle(x, y, x + w, y, x + w, y + h, c);
    Triangle(x, y, x + w, y + h, x, y + h, c);
}

void Canvas::Line(float x0, float y0, float x1, float y1, float width, uint32_t c) {
    if (width < minStroke) width = minStroke;
    float dx = x1 - x0, dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-6f) return;
    dx *= width / 2 / len;
    dy *= width / 2 / len;
    // Flash's round caps reach half a width past each end. A pointed cap costs
    // two triangles and looks the same at this size.
    const float ax = x0 - dy, ay = y0 + dx, bx = x0 + dy, by = y0 - dx;
    const float cx = x1 - dy, cy = y1 + dx, ex = x1 + dy, ey = y1 - dx;
    Triangle(ax, ay, bx, by, ex, ey, c);
    Triangle(ax, ay, ex, ey, cx, cy, c);
    if (width > 1.5f * minStroke) {
        Triangle(ax, ay, x0 - dx, y0 - dy, bx, by, c);
        Triangle(cx, cy, ex, ey, x1 + dx, y1 + dy, c);
    }
}

namespace {
struct Reader {                          // big-endian, bounds-checked
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true;
    uint32_t U(int n) {
        if (end - p < n) { ok = false; p = end; return 0; }
        uint32_t v = 0;
        while (n--) v = v << 8 | *p++;
        return v;
    }
    float F() {
        const uint32_t u = U(4);
        float f;
        memcpy(&f, &u, 4);
        return f;
    }
    std::string S(size_t n) {
        if (size_t(end - p) < n) { ok = false; p = end; return {}; }
        std::string s(reinterpret_cast<const char*>(p), n);
        p += n;
        return s;
    }
};
}  // namespace

bool Art::Load(const uint8_t* data, size_t size) {
    Reader r{data, data + size};
    if (r.S(4) != "NART" || r.U(4) != 1) return false;
    mShapes.assign(r.U(2), {});
    for (auto& s : mShapes) {
        const size_t nt = r.U(2), nl = r.U(2);
        if (!r.ok || size_t(r.end - r.p) < nt * 28 + nl * 24) return false;
        s.tris.resize(nt);
        for (auto& t : s.tris) { t.rgba = r.U(4); for (float& f : t.v) f = r.F(); }
        s.strokes.resize(nl);
        for (auto& l : s.strokes) { l.rgba = r.U(4); for (float& f : l.v) f = r.F(); l.width = r.F(); }
    }
    mSymbols.assign(r.U(2), {});
    for (auto& s : mSymbols) {
        s.name = r.S(r.U(1));
        const size_t frames = r.U(2), labels = r.U(1);
        for (size_t i = 0; i < labels && r.ok; i++) {
            const size_t len = r.U(1);
            const int f = int(r.U(2));
            s.labels.push_back({r.S(len), f});
        }
        s.frames.resize(frames);
        for (auto& f : s.frames) {
            f.resize(r.U(2));
            for (auto& i : f) {
                i.shape = int(r.U(2));
                i.alpha = r.F();
                i.m.a = r.F(); i.m.b = r.F(); i.m.c = r.F(); i.m.d = r.F(); i.m.tx = r.F(); i.m.ty = r.F();
                if (!r.ok || size_t(i.shape) >= mShapes.size()) return false;
            }
        }
        for (size_t c = r.U(1); c && r.ok; c--) {
            const int f = int(r.U(2));
            s.sounds.push_back({f, int(r.U(2))});
        }
        if (r.U(1)) {
            s.pose.resize(frames * 12);
            for (float& f : s.pose) f = r.F();
        }
    }
    for (size_t c = r.U(2); c && r.ok; c--) {
        const uint32_t code = r.U(2);
        const int shape = int(r.U(2));
        const float adv = r.F();
        if (code < 128 && size_t(shape) < mShapes.size()) mGlyphs[code] = {shape, adv};
    }
    mNinja = Find("ninja");
    return r.ok;
}

int Art::Find(const char* name) const {
    for (size_t i = 0; i < mSymbols.size(); i++)
        if (mSymbols[i].name == name) return int(i);
    return -1;
}

int Art::Label(int symbol, const char* label) const {
    for (auto& l : mSymbols[size_t(symbol)].labels)
        if (l.first == label) return l.second;
    return 0;
}

int Art::SoundAt(int symbol, int frame) const {
    for (auto& s : mSymbols[size_t(symbol)].sounds)
        if (s.frame == frame) return s.id;
    return 0;
}

const float* Art::Pose(int frame) const {
    if (mNinja < 0 || frame < 0 || frame >= Frames(mNinja)) return nullptr;
    return &mSymbols[size_t(mNinja)].pose[size_t(frame) * 12];
}

void Art::DrawShape(Canvas& out, const Shape& s, const Matrix& m, float alpha, uint32_t tint) const {
    auto colour = [&](uint32_t c) {
        if (tint != kOwnColour) c = (tint & 0xffffff00u) | (c & 255);
        return alpha >= 1 ? c : (c & 0xffffff00u) | uint32_t(float(c & 255) * (alpha < 0 ? 0 : alpha));
    };
    auto X = [&](float x, float y) { return m.a * x + m.c * y + m.tx; };
    auto Y = [&](float x, float y) { return m.b * x + m.d * y + m.ty; };
    for (auto& t : s.tris)
        out.Triangle(X(t.v[0], t.v[1]), Y(t.v[0], t.v[1]), X(t.v[2], t.v[3]), Y(t.v[2], t.v[3]),
                     X(t.v[4], t.v[5]), Y(t.v[4], t.v[5]), colour(t.rgba));
    if (s.strokes.empty()) return;
    const float scale = std::sqrt(std::fabs(m.a * m.d - m.b * m.c));
    for (auto& l : s.strokes)
        out.Line(X(l.v[0], l.v[1]), Y(l.v[0], l.v[1]), X(l.v[2], l.v[3]), Y(l.v[2], l.v[3]), l.width * scale, colour(l.rgba));
}

void Art::Draw(Canvas& out, int symbol, int frame, const Matrix& m, uint32_t tint) const {
    const auto& frames = mSymbols[size_t(symbol)].frames;
    if (size_t(frame) >= frames.size()) return;
    for (auto& i : frames[size_t(frame)]) DrawShape(out, mShapes[size_t(i.shape)], m * i.m, i.alpha, tint);
}

void Art::Text(Canvas& out, const char* text, float x, float y, float size, uint32_t rgba) const {
    for (; *text; text++) {
        const Glyph& g = mGlyphs[uint8_t(*text) & 127];
        if (g.shape >= 0) DrawShape(out, mShapes[size_t(g.shape)], Matrix::At(x, y, 0, size, size), float(rgba & 255) / 255, rgba | 255);
        x += g.advance * size;
    }
}

float Art::TextWidth(const char* text, float size) const {
    float w = 0;
    for (; *text; text++) w += mGlyphs[uint8_t(*text) & 127].advance;
    return w * size;
}

}  // namespace n
