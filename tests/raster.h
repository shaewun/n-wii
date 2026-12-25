// Tiny software triangle filler (4x4 supersampled) to look at Canvas output on a PC.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include "../src/core/view.h"

struct Raster {
    int w, h, ss = 4;
    std::vector<float> px;
    Raster(int w, int h, uint32_t bg) : w(w), h(h), px(size_t(w * h * ss * ss) * 3) {
        for (size_t i = 0; i < px.size(); i += 3) { px[i] = float(bg >> 24); px[i + 1] = float(bg >> 16 & 255); px[i + 2] = float(bg >> 8 & 255); }
    }
    void Draw(const n::Canvas& c, float scale) {
        const int W = w * ss, H = h * ss;
        for (size_t i = 0; i + 2 < c.verts.size(); i += 3) {
            const n::Vertex* v = &c.verts[i];
            float x[3], y[3];
            for (int k = 0; k < 3; k++) { x[k] = v[k].x * scale * float(ss); y[k] = v[k].y * scale * float(ss); }
            const float area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
            if (area == 0 || !std::isfinite(area)) continue;
            const int x0 = std::max(0, int(std::min({x[0], x[1], x[2]}))), x1 = std::min(W - 1, int(std::max({x[0], x[1], x[2]})) + 1);
            const int y0 = std::max(0, int(std::min({y[0], y[1], y[2]}))), y1 = std::min(H - 1, int(std::max({y[0], y[1], y[2]})) + 1);
            const float a = float(v->rgba & 255) / 255;
            for (int py = y0; py <= y1; py++) for (int qx = x0; qx <= x1; qx++) {
                const float X = float(qx) + 0.5f, Y = float(py) + 0.5f;
                bool in = true;
                for (int k = 0; k < 3 && in; k++) {
                    const int m = (k + 1) % 3;
                    const float e = ((x[m] - x[k]) * (Y - y[k]) - (y[m] - y[k]) * (X - x[k])) * (area > 0 ? 1 : -1);
                    const float dx = (x[m] - x[k]) * (area > 0 ? 1 : -1), dy = (y[m] - y[k]) * (area > 0 ? 1 : -1);
                    in = e > 0 || (e == 0 && (dy < 0 || (dy == 0 && dx > 0)));
                }
                if (!in) continue;
                float* p = &px[size_t(py * W + qx) * 3];
                for (int k = 0; k < 3; k++) p[k] += (float(v->rgba >> (24 - 8 * k) & 255) - p[k]) * a;
            }
        }
    }
    void Draw(const n::View& v, float scale) {
        n::View::Layers l;
        v.DrawStill(l.under, l.over);
        v.DrawMoving(l.back, l.front);
        v.DrawTiles(l.walls);
        for (auto* c : {&l.under, &l.back, &l.over, &l.front, &l.walls}) Draw(*c, scale);
    }
    bool Save(const char* path) const {
        FILE* f = fopen(path, "wb");
        if (!f) return false;
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int k = 0; k < 3; k++) {
            float s = 0;
            for (int j = 0; j < ss; j++) for (int i = 0; i < ss; i++) s += px[size_t((y * ss + j) * w * ss + x * ss + i) * 3 + size_t(k)];
            fputc(int(s / float(ss * ss) + 0.5f), f);
        }
        return fclose(f) == 0;
    }
};
