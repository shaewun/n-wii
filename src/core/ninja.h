#pragma once
#include "entities.h"

namespace n {

struct Buttons { bool jump = false, left = false, right = false; };

class Ragdoll {
public:
    struct Point { Vec2 pos, vel, solver; double r, drag; };
    struct Stick { uint8_t a, b; double w0, w1, minLen, maxLen; };

    Ragdoll();
    void Activate(const Vec2& pos, const Vec2& vel, const Vec2& hitPos, const Vec2& hitForce, const Vec2* pose, const Vec2* poseVel);
    void Explode(Fx&);
    void Integrate(double gravity);
    void SolveConstraints();
    void CollideObjects(Sim&);
    void CollideTiles(Sim&);
    void PostCollision(Sim&);

    bool exploded() const { return mExploded; }
    const Stick* sticks() const { return mSticks[mExploded]; }      // five
    const Point& point(int i) const { return mPoints[mExploded][i]; }

private:
    int Count() const { return mExploded ? 10 : 6; }
    void Respond(Sim&, Point&, double nx, double ny, double pen);
    bool mExploded = false;
    double mExplosion = 0;
    Point mPoints[2][10];
    Stick mSticks[2][5];
};

class Ninja {
public:
    enum State : uint8_t { Standing, Running, Skidding, Jumping, Falling, Wallsliding, Dead, AwaitingDeath, Celebrating, Disabled };
    static constexpr double kRadius = 10;

    Ninja(int index, double x, double y);

    int index() const { return mIndex; }
    const Vec2& pos() const { return mPos; }
    const Vec2& vel() const { return mVel; }
    State state() const { return mState; }
    bool dead() const { return mState == Dead || mState == Disabled; }
    bool inAir() const { return mInAir; }
    const Vec2& floorNormal() const { return mFloorN; }
    const Vec2& wallNormal() const { return mWallN; }
    const Ragdoll& ragdoll() const { return mRag; }

    void Enable() { mState = Standing; }
    void Disable() { mState = Disabled; }

    void Integrate();
    void PreCollision();
    void SolveConstraints() { if (mState == Dead) mRag.SolveConstraints(); }
    void CollideObjects(Sim&);
    void CollideTiles(Sim&);
    void PostCollision(Sim&);
    void Think(Sim&, Buttons);

    void Launch(double x, double y);
    void Kill(EnemyType, double x, double y, double fx, double fy);
    void Win();

private:
    void Respond(double nx, double ny, double pen, bool hard, bool crusher);
    void SetState(State);
    void Jump(Fx&, double x, double y);
    void StartDying(Sim&);

    int mIndex;
    Vec2 mPos, mVel, mOldPos, mOldVel;
    double mGravity, mDrag;
    State mState = Disabled;
    double mJumpTimer = 0;
    bool mWasJump = false, mWasInAir = false, mInAir = false, mNearWall = false;
    Vec2 mWallN, mFloorN, mFloorSum;
    int mFloorCount = 1;
    Vec2 mCrushVec;
    double mCrushDist = 0;
    bool mCrushFlag = false;
    EnemyType mKiller = ENEMY_TIME;
    Vec2 mDeathPos, mDeathForce;
    Ragdoll mRag;
};

}  // namespace n
