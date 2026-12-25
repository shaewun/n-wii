#include "sim.h"
#include <cstring>

namespace n {

namespace {

// Entity sections of a level record, in file order.
enum Section {
    SEC_PLAYER, SEC_MINE, SEC_GOLD, SEC_EXIT, SEC_DOOR_REGULAR, SEC_DOOR_LOCKED, SEC_DOOR_TRAP,
    SEC_LAUNCHPAD, SEC_ONEWAY, SEC_CHAINGUN, SEC_LASER, SEC_ZAP, SEC_CHASER, SEC_FLOORGUARD,
    SEC_BOUNCEBLOCK, SEC_ROCKET, SEC_TURRET, SEC_THWOMP, kSections
};
const int kSectionSize[kSections] = {2, 2, 2, 4, 3, 5, 5, 3, 3, 4, 4, 4, 4, 2, 2, 2, 2, 3};
constexpr double kQuant = 6;      // entity positions are in quarter tiles

Vec2 DirVec(int d) {
    const double k = 1 / 1.4142135623730951;
    static const Vec2 v[8] = {{1, 0}, {k, k}, {0, 1}, {-k, k}, {-1, 0}, {-k, -k}, {0, -1}, {k, -k}};
    return v[d & 7];
}

}  // namespace

bool Sim::Load(const uint8_t* d, size_t size, int players) {
    const uint8_t* end = d + size;
    mEntities.clear();
    grid.Clear();
    mPlayerCount = 0;
    mFrame = 0;
    mWon = false;
    mGold[0] = mGold[1] = 0;

    if (size < 2) return false;
    size_t nameLen = size_t(d[0]) << 8 | d[1];
    d += 2;
    if (size_t(end - d) < nameLen + 4 + kLevelCols * kLevelRows) return false;
    size_t keep = nameLen < sizeof mName - 1 ? nameLen : sizeof mName - 1;
    memcpy(mName, d, keep);
    mName[keep] = 0;
    d += nameLen + 4;             // four unused header bytes

    memset(mTiles, TILE_EMPTY, sizeof mTiles);
    for (int x = 1; x < kCols - 1; x++) {
        mTiles[x] = TILE_EDGE_BOTTOM;
        mTiles[x + (kRows - 1) * kCols] = TILE_EDGE_TOP;
    }
    for (int y = 1; y < kRows - 1; y++) {
        mTiles[y * kCols] = TILE_EDGE_RIGHT;
        mTiles[kCols - 1 + y * kCols] = TILE_EDGE_LEFT;
    }
    mTiles[0] = TILE_EDGE_UL;
    mTiles[kCols - 1] = TILE_EDGE_UR;
    mTiles[(kRows - 1) * kCols] = TILE_EDGE_DL;
    mTiles[kRows * kCols - 1] = TILE_EDGE_DR;
    for (int i = 0; i < kLevelCols * kLevelRows; i++, d++)
        mTiles[1 + i % kLevelCols + (1 + i / kLevelCols) * kCols] = *d < kNumIngameTiles ? *d : uint8_t(TILE_EMPTY);
    BuildTileCollision(mTiles, segs, edges);

    Vec2 starts[2];
    int nStarts = 0, doorId = 0;
    for (int s = 0; s < kSections; s++) {
        if (end - d < 2) return false;
        int count = int16_t(d[0] << 8 | d[1]);
        d += 2;
        if (count > 0 && end - d < ptrdiff_t(count) * kSectionSize[s]) return false;
        for (int i = 0; i < count; i++, d += kSectionSize[s]) {
            const double x = d[0] * kQuant, y = d[1] * kQuant;
            const int dir = kSectionSize[s] >= 3 ? d[2] & 7 : 0;
            const int move = kSectionSize[s] == 4 ? d[3] & 3 : 0;
            Entity* e = nullptr;
            switch (s) {
            case SEC_PLAYER:
                if (nStarts < 2) starts[nStarts++] = {x, y};
                break;
            case SEC_MINE: e = Spawn<Mine>(x, y); break;
            case SEC_GOLD: e = Spawn<Gold>(x, y); break;
            case SEC_EXIT: {
                ExitDoor* door = Spawn<ExitDoor>(x, y);        // joins the grid when opened
                e = Spawn<ExitSwitch>(d[2] * kQuant, d[3] * kQuant, door);
                break;
            }
            case SEC_DOOR_REGULAR:
            case SEC_DOOR_LOCKED:
            case SEC_DOOR_TRAP: {
                const Vec2 v = DirVec(dir);
                const int cx = FloorInt((x - v.x * 12) / 24), cy = FloorInt((y - v.y * 12) / 24);
                const bool horizontal = dir == 0;
                const int e0 = horizontal ? EdgeGrid::At(cx * 2 + 1, cy * 2) : EdgeGrid::At(cx * 2, cy * 2 + 1);
                const int e1 = EdgeGrid::At(cx * 2 + 1, cy * 2 + 1);
                const double px = -v.y * 12, py = v.x * 12;
                const Segment seg = Segment::Line(x + px, y + py, x - px, y - py, true);
                const bool regular = s == SEC_DOOR_REGULAR;
                Door* door = Spawn<Door>(regular ? Door::Regular : s == SEC_DOOR_LOCKED ? Door::Locked : Door::Trap,
                                         doorId++, seg, SegmentGrid::At(cx, cy), e0, e1, horizontal,
                                         regular ? x : d[3] * kQuant, regular ? y : d[4] * kQuant);
                door->Spawn(*this);
                break;
            }
            case SEC_LAUNCHPAD: e = Spawn<Launchpad>(x, y, DirVec(dir)); break;
            case SEC_ONEWAY: e = Spawn<Oneway>(x, y, DirVec(dir)); break;
            case SEC_CHAINGUN: e = Spawn<ChaingunDrone>(x, y, dir / 2, move); break;
            case SEC_LASER: e = Spawn<LaserDrone>(x, y, dir / 2, move); break;
            case SEC_ZAP: e = Spawn<ZapDrone>(x, y, dir / 2, move); break;
            case SEC_CHASER: e = Spawn<ChaserDrone>(x, y, dir / 2, move); break;
            case SEC_FLOORGUARD: e = Spawn<FloorGuard>(x, y); break;
            case SEC_BOUNCEBLOCK: e = Spawn<BounceBlock>(x, y); break;
            case SEC_ROCKET: Spawn<Rocket>(x, y); break;       // joins the grid when fired
            case SEC_TURRET: Spawn<Turret>(x, y); break;       // never touched
            case SEC_THWOMP: {
                const Vec2 v = DirVec(dir);
                e = Spawn<Thwomp>(x, y, int(v.y == 0 ? v.x : v.y), v.y == 0);
                break;
            }
            }
            if (e) grid.Add(e->pos, e);
        }
    }

    if (nStarts == 0) starts[nStarts++] = {32, 32};
    if (nStarts < 2) starts[1] = starts[0];
    mPlayerCount = players == 2 ? 2 : 1;
    if (mPlayerCount == 2) {
        starts[0].x -= 4;
        starts[1].x += 4;
    }
    for (int i = 0; i < 2; i++) {
        mPlayers[i] = Ninja(i, starts[i].x, starts[i].y);
        if (i < mPlayerCount) mPlayers[i].Enable();
    }
    random.seed = 1;
    return true;
}

void Sim::Tick(const Buttons* input) {
    const int np = mPlayerCount;
    mGold[0] = mGold[1] = 0;
    for (auto& e : mEntities) e->Move(*this);
    for (auto& e : mEntities) e->Think(*this);
    for (int i = 0; i < np; i++) {
        mPlayers[i].Integrate();
        mPlayers[i].PreCollision();
    }
    for (int pass = 0; pass < 4; pass++) {
        for (int i = 0; i < np; i++) mPlayers[i].SolveConstraints();
        for (int i = 0; i < np; i++) mPlayers[i].CollideObjects(*this);
        for (int i = 0; i < np; i++) mPlayers[i].CollideTiles(*this);
    }
    for (int i = 0; i < np; i++) mPlayers[i].PostCollision(*this);
    for (int i = 0; i < np; i++) mPlayers[i].Think(*this, input[i]);
    mFrame++;
}

bool Sim::AllDead() const {
    for (int i = 0; i < mPlayerCount; i++)
        if (!mPlayers[i].dead()) return false;
    return true;
}

void Sim::TimeUp() {
    for (int i = 0; i < mPlayerCount; i++) Kill(mPlayers[i], ENEMY_TIME, 0, 0, 0, 0);
}

void Sim::Suicide(int p) { Kill(mPlayers[p], ENEMY_SUICIDE, 0, 0, 0, 0); }

void Sim::ExitReached() {
    mWon = true;
    for (int i = 0; i < mPlayerCount; i++) mPlayers[i].Win();
}

bool Sim::GoldReached(Ninja& p) {
    if (mWon) return false;
    mGold[p.index()]++;
    return true;
}

int Sim::FindTarget(const Vec2& from) {
    // The original compares each later candidate with the first one only, not
    // with the best so far. With two players that is the same thing.
    int best = -1;
    double bestD = 0;
    for (int i = 0; i < mPlayerCount; i++) {
        const Ninja& p = mPlayers[i];
        if (p.dead() || !segs.CanSee(from, p.pos(), Ninja::kRadius)) continue;
        double dx = p.pos().x - from.x, dy = p.pos().y - from.y, d = dx * dx + dy * dy;
        if (best < 0 || d < bestD) {
            best = i;
            bestD = d;
        }
    }
    return best;
}

double Sim::Chance() {
    mCosmeticSeed = mCosmeticSeed * 1664525u + 1013904223u;
    return (mCosmeticSeed >> 8) / 16777216.0;
}

}  // namespace n
