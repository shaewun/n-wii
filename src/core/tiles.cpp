#include "tiles.h"

namespace n {

namespace {

struct Shape { bool exists, circular; double x0, y0, x1, y1, x2, y2; };

Shape Perp(const Shape& s) {      // quarter turn clockwise on screen
    return {s.exists, s.circular, -s.y0, s.x0, -s.y1, s.x1, -s.y2, s.x2};
}

struct Tables {
    Shape surface[kNumTiles] = {};
    Shape rim[12] = {};                    // per side: first half, second half, whole
    bool solidHalf[kNumTiles][8] = {};     // two halves of each side, sides L D R U
    uint8_t edgeX[kNumTiles][6] = {}, edgeY[kNumTiles][6] = {};

    void Turn(int a, int b, int c, int d) {
        const int seq[4] = {a, b, c, d};
        static const int kFrom[8] = {2, 3, 5, 4, 6, 7, 1, 0};
        for (int i = 0; i < 3; i++) {
            surface[seq[i + 1]] = Perp(surface[seq[i]]);
            for (int k = 0; k < 8; k++) solidHalf[seq[i + 1]][k] = solidHalf[seq[i]][kFrom[k]];
        }
    }
    void Flags(int t, std::initializer_list<int> l) { for (int i : l) solidHalf[t][i] = true; }
    void EdgesX(int t, std::initializer_list<int> l) { int i = 0; for (int v : l) edgeX[t][i++] = uint8_t(v); }
    void EdgesY(int t, std::initializer_list<int> l) { int i = 0; for (int v : l) edgeY[t][i++] = uint8_t(v); }
    void TurnEdges(int s, int r90, int r180, int r270) {
        static const int k90Y[6] = {3, 4, 5, 0, 1, 2}, k90X[6] = {2, 1, 0, 5, 4, 3};
        for (int i = 0; i < 6; i++) {
            edgeY[r90][i] = edgeX[s][k90Y[i]];
            edgeX[r90][i] = edgeY[s][k90X[i]];
            edgeX[r180][i] = edgeX[s][5 - i];
            edgeY[r180][i] = edgeY[s][5 - i];
            edgeY[r270][i] = edgeX[s][k90X[i]];
            edgeX[r270][i] = edgeY[s][k90Y[i]];
        }
    }

    Tables() {
        auto line = [](double a, double b, double c, double d) { return Shape{true, false, a, b, c, d, 0, 0}; };
        auto arc = [](double a, double b, double c, double d, double e, double f) { return Shape{true, true, a, b, c, d, e, f}; };

        surface[TILE_HALF_TOP] = line(-1, 0, 1, 0);
        surface[TILE_MED_PP] = line(-1, 1, 1, -1);
        surface[TILE_CONVEX_PP] = arc(-1, 1, 1, -1, -1, -1);
        surface[TILE_CONCAVE_PP] = arc(-1, 1, 1, -1, 1, 1);
        surface[TILE_SMALL_22_PP] = line(-1, 0, 1, -1);
        surface[TILE_SMALL_67_PP] = line(-1, 1, 0, -1);
        surface[TILE_LARGE_22_PP] = line(-1, 1, 1, 0);
        surface[TILE_LARGE_67_PP] = line(0, 1, 1, -1);

        Flags(TILE_FULL, {0, 1, 2, 3, 4, 5, 6, 7});
        Flags(TILE_EDGE_TOP, {6, 7});
        Flags(TILE_HALF_TOP, {0, 4, 6, 7});
        Flags(TILE_MED_PP, {0, 1, 6, 7});
        Flags(TILE_CONVEX_PP, {0, 1, 6, 7});
        Flags(TILE_CONCAVE_PP, {0, 1, 6, 7});
        Flags(TILE_SMALL_22_PP, {0, 6, 7});
        Flags(TILE_SMALL_67_PP, {0, 1, 6});
        Flags(TILE_LARGE_22_PP, {0, 1, 4, 6, 7});
        Flags(TILE_LARGE_67_PP, {0, 1, 2, 6, 7});

        Turn(TILE_EDGE_TOP, TILE_EDGE_RIGHT, TILE_EDGE_BOTTOM, TILE_EDGE_LEFT);
        Turn(TILE_HALF_TOP, TILE_HALF_RIGHT, TILE_HALF_BOTTOM, TILE_HALF_LEFT);
        Turn(TILE_MED_PP, TILE_MED_NP, TILE_MED_NN, TILE_MED_PN);
        Turn(TILE_CONVEX_PP, TILE_CONVEX_NP, TILE_CONVEX_NN, TILE_CONVEX_PN);
        Turn(TILE_CONCAVE_PP, TILE_CONCAVE_NP, TILE_CONCAVE_NN, TILE_CONCAVE_PN);
        Turn(TILE_SMALL_22_PP, TILE_SMALL_67_NP, TILE_SMALL_22_NN, TILE_SMALL_67_PN);
        Turn(TILE_SMALL_67_PP, TILE_SMALL_22_NP, TILE_SMALL_67_NN, TILE_SMALL_22_PN);
        Turn(TILE_LARGE_22_PP, TILE_LARGE_67_NP, TILE_LARGE_22_NN, TILE_LARGE_67_PN);
        Turn(TILE_LARGE_67_PP, TILE_LARGE_22_NP, TILE_LARGE_67_NN, TILE_LARGE_22_PN);

        rim[0] = line(-1, -1, -1, 0);
        rim[1] = line(-1, 0, -1, 1);
        rim[2] = line(-1, -1, -1, 1);
        rim[9] = Perp(rim[1]);
        rim[10] = Perp(rim[0]);
        rim[11] = Perp(rim[2]);
        rim[7] = Perp(rim[10]);
        rim[6] = Perp(rim[9]);
        rim[8] = Perp(rim[11]);
        rim[4] = Perp(rim[6]);
        rim[3] = Perp(rim[7]);
        rim[5] = Perp(rim[8]);

        EdgesX(TILE_FULL, {2, 0, 2, 2, 0, 2});
        EdgesY(TILE_FULL, {2, 0, 2, 2, 0, 2});
        EdgesY(TILE_EDGE_BOTTOM, {0, 0, 2, 0, 0, 2});
        TurnEdges(TILE_EDGE_BOTTOM, TILE_EDGE_LEFT, TILE_EDGE_TOP, TILE_EDGE_RIGHT);
        EdgesX(TILE_HALF_BOTTOM, {0, 0, 0, 2, 0, 2});
        EdgesY(TILE_HALF_BOTTOM, {0, 2, 2, 0, 2, 2});
        TurnEdges(TILE_HALF_BOTTOM, TILE_HALF_LEFT, TILE_HALF_TOP, TILE_HALF_RIGHT);
        for (int t : {TILE_CONCAVE_PP, TILE_MED_PP}) {
            EdgesX(t, {2, 0, 1, 2, 1, 0});
            EdgesY(t, {2, 0, 1, 2, 1, 0});
            TurnEdges(t, t + 1, t + 2, t + 3);
        }
        EdgesX(TILE_CONVEX_PP, {2, 0, 1, 2, 0, 1});
        EdgesY(TILE_CONVEX_PP, {2, 0, 1, 2, 0, 1});
        TurnEdges(TILE_CONVEX_PP, TILE_CONVEX_NP, TILE_CONVEX_NN, TILE_CONVEX_PN);
        EdgesX(TILE_SMALL_22_PP, {2, 0, 1, 0, 0, 0});
        EdgesY(TILE_SMALL_22_PP, {2, 1, 0, 2, 1, 0});
        TurnEdges(TILE_SMALL_22_PP, TILE_SMALL_67_NP, TILE_SMALL_22_NN, TILE_SMALL_67_PN);
        EdgesX(TILE_SMALL_67_PP, {2, 1, 0, 2, 1, 0});
        EdgesY(TILE_SMALL_67_PP, {2, 0, 1, 0, 0, 0});
        TurnEdges(TILE_SMALL_67_PP, TILE_SMALL_22_NP, TILE_SMALL_67_NN, TILE_SMALL_22_PN);
        EdgesX(TILE_LARGE_22_PP, {2, 0, 2, 2, 0, 1});
        EdgesY(TILE_LARGE_22_PP, {2, 0, 1, 2, 0, 1});
        TurnEdges(TILE_LARGE_22_PP, TILE_LARGE_67_NP, TILE_LARGE_22_NN, TILE_LARGE_67_PN);
        EdgesX(TILE_LARGE_67_PP, {2, 0, 1, 2, 0, 1});
        EdgesY(TILE_LARGE_67_PP, {2, 0, 2, 2, 0, 1});
        TurnEdges(TILE_LARGE_67_PP, TILE_LARGE_22_NP, TILE_LARGE_67_NN, TILE_LARGE_22_PN);
    }
};

const Tables& T() {
    static const Tables t;
    return t;
}

Segment MakeSegment(const Shape& s, double x, double y) {
    const double h = kHalf;
    return s.circular ? Segment::Arc(x + s.x2 * h, y + s.y2 * h, x + s.x0 * h, y + s.y0 * h, x + s.x1 * h, y + s.y1 * h)
                      : Segment::Line(x + s.x0 * h, y + s.y0 * h, x + s.x1 * h, y + s.y1 * h);
}

}  // namespace

TileSurface GetTileSurface(int type) {
    const Shape& s = T().surface[type];
    return {s.exists, s.circular, s.x0, s.y0, s.x1, s.y1, s.x2, s.y2};
}

void BuildTileCollision(const uint8_t* tiles, SegmentGrid& segs, EdgeGrid& edges) {
    const Tables& t = T();
    segs.Clear();
    edges.Clear();
    for (int row = 0; row < kRows; row++) {
        for (int col = 0; col < kCols; col++) {
            const int i = col + row * kCols, type = tiles[i];
            const int near[4] = {
                col == 0 ? 0 : tiles[i - 1],                // outside counts as empty
                row == kRows - 1 ? 0 : tiles[i + kCols],
                col == kCols - 1 ? 0 : tiles[i + 1],
                row == 0 ? 0 : tiles[i - kCols],
            };
            const double x = col * kCell + kHalf, y = row * kCell + kHalf;
            for (int side = 0; side < 4; side++) {
                // Only where this tile's side is solid and the neighbour's isn't.
                bool a = t.solidHalf[type][side * 2] && !t.solidHalf[near[side]][(side * 2 + 4) % 8];
                bool b = t.solidHalf[type][side * 2 + 1] && !t.solidHalf[near[side]][(side * 2 + 5) % 8];
                if (a || b) segs.Add(col, row, MakeSegment(t.rim[side * 3 + (a && b ? 2 : a ? 0 : 1)], x, y));
            }
            if (t.surface[type].exists) segs.Add(col, row, MakeSegment(t.surface[type], x, y));

            for (int k = 0; k < 3; k++)
                for (int m = 0; m < 2; m++) {
                    edges.LoadX(EdgeGrid::At(col * 2 - 1 + k, row * 2 + m), t.edgeX[type][k + m * 3]);
                    edges.LoadY(EdgeGrid::At(col * 2 + m, row * 2 - 1 + k), t.edgeY[type][k + m * 3]);
                }
        }
    }
}

}  // namespace n
