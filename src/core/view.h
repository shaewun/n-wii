// Draws a running level: picks each object's animation from its state, steps
// the timelines and particles once per tick, and collects sounds to play.
// Reads the simulation; only the flags marked "cleared by the view" and the
// ragdoll's starting pose go back.
#pragma once
#include "art.h"
#include "fx.h"
#include "sim.h"

namespace n {

class View : public Fx {
public:
    static constexpr float kWidth = kCols * 24, kHeight = kRows * 24;
    static constexpr uint32_t kBackground = 0xcacad0ff;

    explicit View(const Art& art);
    void Start(Sim& sim);                // after Sim::Load; also becomes its Fx
    void BeginTick();                    // before Sim::Tick
    void EndTick();                      // after Sim::Tick
    // Six layers, drawn in this order. Only `back` and `front` need redoing each
    // frame. `under` and `over` hold objects at rest (gold, mines, doors, pads,
    // bases) and change when stillVersion() does; walls change per level.
    struct Layers { Canvas under, back, over, front, walls; };
    void DrawMoving(Canvas& back, Canvas& front) const;
    void DrawStill(Canvas& under, Canvas& over) const;
    void DrawTiles(Canvas& walls) const;
    uint32_t stillVersion() const { return mStill; }

    // Sound ids (as in the SWF) to start this tick.
    const std::vector<int>& sounds() const { return mSounds; }
    // Volume 0..1 of the looping skid and wall-slide sounds this tick.
    float skidVolume() const { return mSkid; }
    float slideVolume() const { return mSlide; }
    int skidSound() const { return mSkidId; }
    int slideSound() const { return mSlideId; }

    uint32_t playerColour[2] = {0x000000ff, 0x5a1e1eff};

    void Sound(Sfx) override;
    void Zap(double x, double y, double radians) override;
    void ZapThwomp(const Vec2&, double x, double y, bool horizontal) override;
    void Explosion(const Vec2&) override;
    void LaserCharge(const Vec2&) override;
    void ChainBullet(const Vec2& from, const Vec2& to) override;
    void TurretBullet(const Vec2& from, const Vec2& to) override;
    void RocketSmoke(const Vec2&, double radians) override;
    void Blood(double x, double y, double vx, double vy, int count) override;
    void RagBlood(double x, double y, double vx, double vy) override;
    void RagDust(const Vec2&, double r, double vx, double vy, double amount) override;
    void JumpDust(double x, double y, double degrees) override;
    void WallDust(const Vec2&, double r, const Vec2& normal, double speed) override;
    void LandDust(double x, double y, double degrees, double speed) override;
    void FloorDust(const Vec2&, double r, const Vec2& normal, double degrees, int dir, double speed) override;
    bool NinjaPose(int player, Vec2 pos[6], Vec2 vel[6]) override;

private:
    struct Clip { int16_t symbol = -1; int16_t frame = 0; bool playing = false; };
    struct Actor {                       // one per entity
        Clip body, extra;                // extra: switch, crosshair, rocket or blast
        int state = 0, state2 = 0;
        float orn = 0;
        Vec2 beam;                       // laser: where it hits
        int16_t restFrame = 0;           // frame shown in the still layers, -1 while animating
    };
    struct Particle { int16_t symbol, frame; Matrix m; };
    enum FxKind { Dust, BloodDrop, Bullet, ChainDebris, ChainFlash, LaserChargeFx, LaserSpark, ZapFx, ZapV, TurretShot, TurretDebris, FireBurst, FireBall, Smoke, kFxKinds };
    struct NinjaView {
        int anim = 0, frame = 0, prevFrame = 0;
        bool playing = false;
        double orn = 0, leftover = 0;
        int facing = 1;
    };
    static constexpr size_t kMaxParticles = 400, kSoftLimit = 100;

    void Go(Clip& c, const char* label, bool play);
    void Advance(Clip& c);
    bool Stops(int symbol, int frame) const;
    void UpdateActor(Entity& e, Actor& a);
    void DrawUnder(Canvas& out, const Entity& e, const Actor& a) const;
    void DrawOver(Canvas& out, const Entity& e, const Actor& a) const;
    void UpdateNinja(Ninja& p, NinjaView& v);
    bool Spawn(FxKind kind, double x, double y, double degrees, double sx, double sy, bool limited = false, bool back = false);
    double Rnd();
    void Play(int id) { if (id) mSounds.push_back(id); }
    void DrawClip(Canvas& out, const Clip& c, const Matrix& m) const { if (c.symbol >= 0) mArt.Draw(out, c.symbol, c.frame, m); }

    const Art& mArt;
    Sim* mSim = nullptr;
    std::vector<Actor> mActors;
    std::vector<Particle> mBack, mFront;
    NinjaView mNinjas[2];
    std::vector<int> mSounds;
    struct StopFrame { int16_t symbol, frame; };
    std::vector<StopFrame> mStops;
    uint32_t mSeed = 0x2545f491, mStill = 0;
    float mSkid = 0, mSlide = 0;
    bool mGoldPlayed = false;
    int mGoldSound = 0, mSkidId = 0, mSlideId = 0;
    int16_t mFxSymbols[kFxKinds][3];
    int mFxCount[kFxKinds];
    int mNinja, mBody, mArm, mLeg, mTiles, mEye, mGunEye, mBlast, mPlayerSfx, mRagSfx;
};

}  // namespace n
