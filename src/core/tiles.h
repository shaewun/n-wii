#pragma once
#include "collide.h"

namespace n {

enum TileType {
    TILE_EMPTY = 0, TILE_FULL = 1,
    TILE_HALF_TOP = 2, TILE_HALF_RIGHT, TILE_HALF_BOTTOM, TILE_HALF_LEFT,
    TILE_MED_PP = 6, TILE_MED_NP, TILE_MED_NN, TILE_MED_PN,
    TILE_CONVEX_PP = 10, TILE_CONVEX_NP, TILE_CONVEX_NN, TILE_CONVEX_PN,
    TILE_CONCAVE_PP = 14, TILE_CONCAVE_NP, TILE_CONCAVE_NN, TILE_CONCAVE_PN,
    TILE_SMALL_22_PP = 18, TILE_SMALL_22_NP, TILE_SMALL_22_NN, TILE_SMALL_22_PN,
    TILE_LARGE_22_PP = 22, TILE_LARGE_22_NP, TILE_LARGE_22_NN, TILE_LARGE_22_PN,
    TILE_SMALL_67_PP = 26, TILE_SMALL_67_NP, TILE_SMALL_67_NN, TILE_SMALL_67_PN,
    TILE_LARGE_67_PP = 30, TILE_LARGE_67_NP, TILE_LARGE_67_NN, TILE_LARGE_67_PN,
    kNumIngameTiles = 34,
    // The solid rim around the 31x23 playfield.
    TILE_EDGE_TOP = 34, TILE_EDGE_RIGHT, TILE_EDGE_BOTTOM, TILE_EDGE_LEFT,
    TILE_EDGE_UL = 38, TILE_EDGE_UR, TILE_EDGE_DL, TILE_EDGE_DR,
    kNumTiles = 42
};

// Fills both grids from a grid of tile types (kCols * kRows, rim included).
void BuildTileCollision(const uint8_t* tiles, SegmentGrid& segs, EdgeGrid& edges);

// Outline of a tile's sloped/curved surface in -1..1 tile space, for drawing.
struct TileSurface { bool exists, circular; double x0, y0, x1, y1, cx, cy; };
TileSurface GetTileSurface(int type);

}  // namespace n
