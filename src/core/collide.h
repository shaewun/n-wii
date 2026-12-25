#pragma once
#include <vector>
#include "nmath.h"

namespace n {

constexpr int kLevelCols = 31, kLevelRows = 23;
constexpr int kCols = kLevelCols + 2, kRows = kLevelRows + 2;   // with rim
constexpr double kCell = 24, kHalf = 12;

// One piece of level geometry: a line, a line without a back side (doors), or
// a quarter circle.
struct Segment {
    enum Kind : uint8_t { Linear, LinearDoubleSided, Circular } kind;
    Vec2 p0, p1, centre;

    static Segment Line(double x0, double y0, double x1, double y1, bool doubleSided = false);
    static Segment Arc(double cx, double cy, double x0, double y0, double x1, double y1);

    void ClosestPoint(const Vec2& p, Vec2& out) const;
    bool ClosestPointBackfacing(const Vec2& p, Vec2& out) const;
    // Time (0..1) at which a point moving from pos by vel hits this segment;
    // -1 if already touching, 2 if it misses.
    double IntersectRay(const Vec2& pos, const Vec2& vel, Vec2& hit, Vec2& normal) const;
};

template <int COLS, int ROWS>
struct GridIndex {
    static constexpr int kCells = COLS * ROWS;
    static int At(int x, int y) {
        x = IMax(0, IMin(COLS - 1, x));
        y = IMax(0, IMin(ROWS - 1, y));
        return y * COLS + x;
    }
};

class SegmentGrid : public GridIndex<kCols, kRows> {
public:
    void Clear();
    void Add(int x, int y, const Segment& s);
    void DoorAdd(int cell, const Segment& s, int id);
    void DoorRemove(int cell, int id);

    // Distance from (x,y) along the unit vector (dx,dy) to the first wall, or
    // -1 on failure. hit/normal receive the contact.
    double Raycast(double x, double y, double dx, double dy, Vec2& hit, Vec2& normal) const;
    bool CanSee(const Vec2& from, const Vec2& target, double targetRadius) const;
    // Closest surface point within radius. 1 = in front of it, -1 = behind it,
    // 0 = nothing near.
    int ClosestPoint(const Vec2& p, double radius, Vec2& out) const;

    // Calls fn(segment) for every segment in the cells touching the box, in the
    // original's order (rows outer, columns inner).
    template <class F>
    void ForRegion(double x0, double y0, double x1, double y1, F fn) const {
        int cx0 = FloorInt(x0 / kCell), cx1 = FloorInt(x1 / kCell);
        int cy0 = FloorInt(y0 / kCell), cy1 = FloorInt(y1 / kCell);
        for (int cy = cy0; cy <= cy1; cy++)
            for (int cx = cx0; cx <= cx1; cx++)
                for (const Entry& e : mCells[At(cx, cy)])
                    if (!fn(e.seg)) return;
    }

private:
    struct Entry { Segment seg; int door; };
    double IntersectCell(int cx, int cy, const Vec2& p, const Vec2& v, Vec2& hit, Vec2& n) const;
    std::vector<Entry> mCells[kCells];
};

enum EdgeState : uint8_t { EDGE_EMPTY = 0, EDGE_PARTIAL = 1, EDGE_SOLID = 2 };

// Half-tile grid of edges, used by things that move along the grid.
class EdgeGrid : public GridIndex<kCols * 2, kRows * 2> {
public:
    void Clear();
    void LoadX(int cell, int state) { Load(mTileX[cell], state); }
    void LoadY(int cell, int state) { Load(mTileY[cell], state); }
    void DoorChange(int cell, bool horizontal, int delta);

    static int Coord(double v) { return FloorInt(v / kHalf); }
    static int EdgeToWorld(int coord, int dir) { return int((coord + IMax(0, dir)) * kHalf); }

    bool IsEmpty(int x, int y, int dx, int dy) const;
    bool IsSolidIgnoringDoors(int x, int y, int dx, int dy) const;
    bool IsEmptyColumn(int x, int y0, int y1, int dir) const;
    bool IsEmptyRow(int y, int x0, int x1, int dir) const;
    bool ScanHorizontal(int y0, int y1, int from, int to) const;
    bool ScanHorizontalDir(int y0, int y1, int from, int to, int dir) const;
    bool ScanVerticalDir(int x0, int x1, int from, int to, int dir) const;
    int SweepHorizontal(int y0, int y1, int from, int dir) const;
    int SweepVertical(int x0, int x1, int from, int dir) const;

private:
    static void Load(uint8_t& cur, int state) {
        if (cur == EDGE_SOLID && state == EDGE_SOLID) cur = EDGE_EMPTY;
        else cur = uint8_t(IMax(cur, state));
    }
    static int Offset(int x, int y, int dx, int dy) {
        return dy == 0 ? (dx == -1 ? At(x - 1, y) : At(x, y))
                       : (dy == -1 ? At(x, y - 1) : At(x, y));
    }
    uint8_t mTileX[kCells], mTileY[kCells], mDoorX[kCells], mDoorY[kCells];
};

double PenetrationSquareVsPoint(const Vec2& square, double half, const Vec2& p, Vec2& normal);
bool OverlapCircleVsSegment(const Vec2& c, double r, const Vec2& a, const Vec2& b, double len);
bool OverlapCircles(const Vec2& a, double ra, const Vec2& b, double rb);

}  // namespace n
