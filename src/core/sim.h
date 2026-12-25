#pragma once
#include "ninja.h"
#include "tiles.h"

namespace n {

// One running level.
class Sim {
public:
    Sim() {}
    Sim(const Sim&) = delete;
    Sim& operator=(const Sim&) = delete;

    // `data` is one level record in N v2.0's format: a length-prefixed name,
    // then the editor's saved bytes. Returns false if it is malformed.
    bool Load(const uint8_t* data, size_t size, int players = 1);

    void Tick(const Buttons* input);

    const char* name() const { return mName; }
    const uint8_t* tiles() const { return mTiles; }        // kCols * kRows
    const std::vector<std::unique_ptr<Entity>>& entities() const { return mEntities; }
    int playerCount() const { return mPlayerCount; }
    Ninja& player(int i) { return mPlayers[i]; }
    uint32_t frame() const { return mFrame; }
    int goldThisTick(int player) const { return mGold[player]; }
    bool won() const { return mWon; }
    bool done() const { return mWon || AllDead(); }
    void TimeUp();
    void Suicide(int player);
    void SetFx(Fx* fx) { mFx = fx ? fx : &mNoFx; }

    // ---- used by entities and players ----
    Fx& fx() { return *mFx; }
    SegmentGrid segs;
    EdgeGrid edges;
    EntityGrid grid;
    SimRandom random;
    int FindTarget(const Vec2& from);                      // nearest-listed visible player or -1
    void Kill(Ninja& p, EnemyType t, double x, double y, double fx, double fy) { if (!invincible) p.Kill(t, x, y, fx, fy); }
    bool invincible = false;                               // for tests
    void ExitReached();
    bool GoldReached(Ninja& p);
    double Chance();                                       // cosmetic randomness only

private:
    bool AllDead() const;
    template <class T, class... A> T* Spawn(A... a) {
        T* e = new T(a...);
        mEntities.emplace_back(e);
        return e;
    }
    Fx mNoFx;
    Fx* mFx = &mNoFx;
    char mName[128] = "";
    uint8_t mTiles[kCols * kRows] = {};
    std::vector<std::unique_ptr<Entity>> mEntities;
    Ninja mPlayers[2] = {Ninja(0, 0, 0), Ninja(1, 0, 0)};
    int mPlayerCount = 0;
    int mGold[2] = {0, 0};
    uint32_t mFrame = 0;
    bool mWon = false;
    uint32_t mCosmeticSeed = 12345;
};

}  // namespace n
