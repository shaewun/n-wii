// The game's vector art as built by tools/build_art.py, and the triangle list
// everything is drawn into. No engine or console code.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace n {

struct Matrix {                          // x' = a*x + c*y + tx, y' = b*x + d*y + ty
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    static Matrix At(double x, double y, double radians = 0, double sx = 1, double sy = 1);
    Matrix operator*(const Matrix& m) const;       // apply m first
};

struct Vertex { float x, y; uint32_t rgba; };

// Triangles in stage units (792 x 600), drawn in order.
struct Canvas {
    std::vector<Vertex> verts;
    float minStroke = 1;                 // one screen pixel in stage units
    void Clear() { verts.clear(); }
    void Triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgba);
    void Line(float x0, float y0, float x1, float y1, float width, uint32_t rgba);
    void Rect(float x, float y, float w, float h, uint32_t rgba);
};

class Art {
public:
    static constexpr uint32_t kOwnColour = 0;      // no recolouring
    bool Load(const uint8_t* data, size_t size);

    int Find(const char* symbol) const;            // -1 if absent
    int Frames(int symbol) const { return int(mSymbols[size_t(symbol)].frames.size()); }
    int Label(int symbol, const char* label) const;   // 0-based frame, or 0
    int SoundAt(int symbol, int frame) const;      // sound id started on that frame, or 0
    const float* Pose(int frame) const;            // ninja only: six x,y pairs, or null

    // `tint` replaces the art's colours with one opaque RGBA colour.
    void Draw(Canvas&, int symbol, int frame, const Matrix&, uint32_t tint = kOwnColour) const;
    void Text(Canvas&, const char* text, float x, float y, float size, uint32_t rgba) const;   // y is the baseline
    float TextWidth(const char* text, float size) const;

private:
    struct Tri { uint32_t rgba; float v[6]; };
    struct Stroke { uint32_t rgba; float v[4], width; };
    struct Shape { std::vector<Tri> tris; std::vector<Stroke> strokes; };
    struct Inst { int shape; float alpha; Matrix m; };
    struct Sound { int frame, id; };
    struct Symbol {
        std::string name;
        std::vector<std::vector<Inst>> frames;
        std::vector<std::pair<std::string, int>> labels;
        std::vector<Sound> sounds;
        std::vector<float> pose;
    };
    struct Glyph { int shape = -1; float advance = 0; };
    void DrawShape(Canvas&, const Shape&, const Matrix&, float alpha, uint32_t tint) const;
    std::vector<Shape> mShapes;
    std::vector<Symbol> mSymbols;
    Glyph mGlyphs[128];
    int mNinja = -1;
};

}  // namespace n
