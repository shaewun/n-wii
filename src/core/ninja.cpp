#include "sim.h"

namespace n {

// Per-tick constants at 60 Hz. The powers are x^(40/60), written out so that
// every platform uses the same bits instead of its own pow().
static constexpr double kMaxSpeed = Ninja::kRadius * 0.5 * kStep;
static constexpr double kGroundAccel = 0.15 * kStep * kStep;
static constexpr double kAirAccel = 0.1 * kStep * kStep;
static constexpr double kNormGrav = 0.15 * kStep * kStep;
static constexpr double kJumpGrav = 0.025 * kStep * kStep;
static constexpr double kNormDrag = 0.9933221725495059;      // 0.99
static constexpr double kWinDrag = 0.8617738760127536;       // 0.8
static constexpr double kWallFriction = 0.9113380468927672;  // 0.87
static constexpr double kSkidFriction = 0.945929024885772;   // 0.92
static constexpr double kStandFriction = 0.8617738760127536; // 0.8
static constexpr double kMaxJumpTime = 30 * kTime;
static constexpr double kTerminalVel = Ninja::kRadius * 0.9 * kStep;
static constexpr double kJumpX = 1, kJumpY = 3;

static double Degrees(double r) { return r / kPi * 180; }

Ninja::Ninja(int index, double x, double y) : mIndex(index), mGravity(kNormGrav), mDrag(kNormDrag) {
    mPos = {x, y};
    mFloorN = {0, -1};
}

void Ninja::Integrate() {
    if (mState == Disabled) return;
    if (mState == Dead) {
        mRag.Integrate(kNormGrav);
        return;
    }
    mVel.x *= mDrag;
    mVel.y *= mDrag;
    mVel.y += mGravity;
    mPos.x += mVel.x;
    mPos.y += mVel.y;
}

void Ninja::PreCollision() {
    if (mState == Disabled || mState == Dead) return;
    mOldVel = mVel;
    mFloorCount = 0;
    mFloorSum = {0, 0};
    mCrushVec = {0, 0};
    mCrushDist = 0;
    mCrushFlag = false;
}

void Ninja::Respond(double nx, double ny, double pen, bool hard, bool crusher) {
    mPos.x += pen * nx;
    mPos.y += pen * ny;
    if (crusher) mCrushFlag = true;
    if (hard || crusher) {
        mCrushVec.x += pen * nx;
        mCrushVec.y += pen * ny;
        mCrushDist += std::fabs(pen);
    }
    if (hard) {
        const double into = mVel.x * nx + mVel.y * ny;
        if (into < 0) {
            mVel.x -= into * nx;
            mVel.y -= into * ny;
        }
    } else {
        mVel.x += pen * nx;
        mVel.y += pen * ny;
    }
    if (ny < 0) {
        ++mFloorCount;
        mFloorSum.x += nx;
        mFloorSum.y += ny;
    }
}

void Ninja::CollideObjects(Sim& sim) {
    if (mState == Dead) {
        mRag.CollideObjects(sim);
        return;
    }
    Entity* near[EntityGrid::kMaxNear];
    const int count = sim.grid.Gather(mPos, near);
    for (int i = 0; i < count; i++) {
        Contact c;
        if (near[i]->CollidePhysical(c, mPos, mVel, mOldPos, kRadius))
            Respond(c.nx, c.ny, c.pen, c.hard, near[i]->type == EntityType::Thwomp);
    }
}

void Ninja::CollideTiles(Sim& sim) {
    if (mState == Dead) {
        mRag.CollideTiles(sim);
        return;
    }
    Vec2 cp;
    for (int i = 0; i < 32; i++) {
        const int side = sim.segs.ClosestPoint(mPos, kRadius, cp);
        if (side == 0) return;
        double dx = mPos.x - cp.x, dy = mPos.y - cp.y;
        const double d = std::sqrt(dx * dx + dy * dy);
        const double pen = kRadius - side * d;
        if (pen < 1e-7 || d == 0) return;
        dx /= d;
        dy /= d;
        Respond(dx, dy, side * pen, true, false);
    }
}

void Ninja::PostCollision(Sim& sim) {
    if (mState == Disabled) return;
    if (mState == Dead) {
        mRag.PostCollision(sim);
        return;
    }
    mOldPos = mPos;
    const double margin = 0.1;
    bool haveWall = false;
    double wallX = 0;
    auto wall = [&](double x) {
        if (!haveWall) {
            haveWall = true;
            wallX = x;
        }
    };

    Entity* near[EntityGrid::kMaxNear];
    const int count = sim.grid.Gather(mPos, near);
    Vec2 out;
    for (int i = 0; i < count; i++)
        if (near[i]->CollideLogical(sim, this, out, mPos, mVel, mOldPos, kRadius, margin) && out.y == 0) wall(out.x);

    const double reach = kRadius + margin;
    sim.segs.ForRegion(mPos.x - reach, mPos.y - reach, mPos.x + reach, mPos.y + reach, [&](const Segment& s) {
        Vec2 cp;
        s.ClosestPoint(mPos, cp);
        const double dx = mPos.x - cp.x, dy = mPos.y - cp.y;
        const double d = std::sqrt(dx * dx + dy * dy);
        if (dy == 0 && d <= reach && d != 0) wall(dx * (1 / d));
        return !haveWall;
    });

    mWasInAir = mInAir;
    mInAir = true;
    mNearWall = haveWall;
    if (haveWall) mWallN = {wallX, 0};
    if (mFloorCount > 0) {
        mInAir = false;
        const double len = mFloorSum.Len();
        if (len == 0) mFloorN = {0, -1};
        else mFloorN = {mFloorSum.x / len, mFloorSum.y / len};
        if (mWasInAir) {
            double impact = mOldVel.x * mFloorN.x + mOldVel.y * mFloorN.y;
            impact = impact - 2 * std::fabs(mFloorN.y) * kStep;
            if (impact < -kTerminalVel) {
                mVel = mOldVel;
                sim.Kill(*this, ENEMY_FALL, mPos.x, mPos.y, 0, 0);
            }
        }
    }
    if (mCrushFlag && mCrushDist > 0 && mCrushVec.Len() / mCrushDist < 0.05)
        sim.Kill(*this, ENEMY_CRUSH, mPos.x, mPos.y, 0, 0);
}

void Ninja::SetState(State s) {
    if (mState == Jumping) mGravity = kNormGrav;
    mState = s;
}

void Ninja::Jump(Fx& fx, double x, double y) {
    SetState(Jumping);
    mGravity = kJumpGrav;
    if (mVel.x * x < 0) mVel.x = 0;
    if (mVel.y * y < 0) mVel.y = 0;
    mPos.x += x * kJumpX * kStep;
    mPos.y += y * kJumpY * kStep;
    mVel.x += x * kJumpX * kStep;
    mVel.y += y * kJumpY * kStep;
    mJumpTimer = 0;
    fx.Sound(Sfx::Jump);
}

void Ninja::StartDying(Sim& sim) {
    enum { Explosive, Fell, Crushed, Lasered, Electric, Bullet };
    static const uint8_t kHow[12] = {Explosive, Fell, Crushed, Explosive, Electric, Bullet, Lasered, Bullet, Explosive, Electric, Electric, Explosive};
    Fx& fx = sim.fx();
    Vec2 pose[6], poseVel[6];
    const bool have = fx.NinjaPose(mIndex, pose, poseVel);
    mRag.Activate(mPos, mVel, mDeathPos, mDeathForce, have ? pose : nullptr, have ? poseVel : nullptr);
    const int how = kHow[mKiller];
    if (how == Explosive) mRag.Explode(fx);
    fx.Blood(mDeathPos.x, mDeathPos.y, mDeathForce.x, mDeathForce.y, 3 + int(sim.Chance() * 4));
    const bool coin = sim.Chance() < 0.5;
    switch (how) {
    case Explosive: fx.Sound(coin ? Sfx::Explode1 : Sfx::Explode2); break;
    case Fell: fx.Sound(Sfx::Fall); break;
    case Lasered: fx.Sound(Sfx::Laser); break;
    case Electric: fx.Sound(coin ? Sfx::Zap1 : Sfx::Zap2); break;
    default: fx.Sound(coin ? Sfx::Shot1 : Sfx::Shot2); break;
    }
    mState = Dead;
}

void Ninja::Think(Sim& sim, Buttons in) {
    Fx& fx = sim.fx();
    const bool pressed = in.jump && !mWasJump;
    mWasJump = in.jump;
    if (mState == Disabled || mState == Dead) return;
    if (mState == AwaitingDeath) {
        StartDying(sim);
        return;
    }
    if (mState == Celebrating) {
        mDrag = mInAir ? kNormDrag : kWinDrag;
        return;
    }

    double vx = mVel.x, vy = mVel.y;
    const double steer = (in.left ? -1 : 0) + (in.right ? 1 : 0);

    if (mInAir) {
        const double want = vx + steer * kAirAccel;
        if (std::fabs(want) < kMaxSpeed) vx = want;
        mVel.x = vx;
        if (mState < Jumping) {
            SetState(Falling);
            return;
        }
        if (mState == Jumping) {
            ++mJumpTimer;
            if (!in.jump || mJumpTimer > kMaxJumpTime) SetState(Falling);
            return;
        }
        if (mNearWall) {
            if (pressed) {
                const bool climb = mState == Wallsliding && steer * mWallN.x < 0;
                const double jx = climb ? 1 : 1.5, jy = climb ? 0.5 : 0.7;
                fx.JumpDust(mPos.x - mWallN.x * kRadius, mPos.y - mWallN.y * kRadius, mWallN.x * 90);
                Jump(fx, mWallN.x * jx, mWallN.y - jy);
                return;
            }
            if (mState == Wallsliding) {
                if (0 < steer * mWallN.x) {
                    SetState(Falling);
                    return;
                }
                mVel.y *= kWallFriction;
                fx.WallDust(mPos, kRadius, mWallN, Min(4, std::fabs(vy)));
                return;
            }
            if (0 < vy && steer * mWallN.x < 0) SetState(Wallsliding);
        } else if (mState == Wallsliding) {
            SetState(Falling);
        }
        return;
    }

    const double want = vx + steer * kGroundAccel;
    if (std::fabs(want) < kMaxSpeed) vx = want;
    mVel.x = vx;
    if (mState > Skidding) {                               // just landed
        fx.LandDust(mPos.x - mFloorN.x * kRadius, mPos.y - mFloorN.y * kRadius,
                    90 + Degrees(std::atan2(mFloorN.y, mFloorN.x)), std::fabs(mVel.x) + mVel.y);
        fx.Sound(Sfx::Land);
        SetState(0 < vx * steer ? Running : Skidding);
        return;
    }
    if (pressed) {
        fx.JumpDust(mPos.x - mFloorN.x * kRadius, mPos.y - mFloorN.y * kRadius,
                    90 + Degrees(std::atan2(mFloorN.y, mFloorN.x)));
        if (steer * mFloorN.x < 0) Jump(fx, 0, -0.7);      // jumping uphill
        else Jump(fx, mFloorN.x, mFloorN.y);
        return;
    }
    const double along = std::fabs(vx * -mFloorN.y + vy * mFloorN.x);
    if (mState == Running) {
        if (steer * (vx * along) <= 0) {
            SetState(Skidding);
            return;
        }
        if (steer * mFloorN.x < 0) {                       // running uphill: extra push
            double py = -std::fabs(mFloorN.x);
            double px = mFloorN.x < 0 ? -mFloorN.y : mFloorN.y;
            const double steep = std::fabs(mFloorN.y);
            px *= 0.5 * steep;
            py *= 0.5 * steep;
            const double nx = vx + px * kGroundAccel, ny = vy + py * kGroundAccel;
            if (std::fabs(want) < kMaxSpeed) {
                vx = nx;
                vy = ny;
            }
            mVel = {vx, vy};
        }
        return;
    }
    if (mState == Skidding) {
        const double dirSpeed = vx * along;
        if (0 < dirSpeed * steer) {
            SetState(Running);
            return;
        }
        if (along < 0.1 && mFloorN.x == 0) {
            SetState(Standing);
            return;
        }
        fx.FloorDust(mPos, kRadius, mFloorN, std::atan2(mFloorN.x, -mFloorN.y) * (180 / kPi), dirSpeed < 0 ? -1 : 1, along);
        if (vy < 0 && mFloorN.x != 0) {                    // sliding up a slope
            const double lost = std::fabs(vx * kSkidFriction - vx);
            double slow = std::fabs(lost * mFloorN.y);
            slow = slow * (mFloorN.y * mFloorN.y);
            const double speed = std::sqrt(vx * vx + vy * vy), next = speed - slow;
            vx /= speed;
            vy /= speed;
            vx *= next;
            vy *= next;
        } else {
            vx *= kSkidFriction;
        }
        mVel = {vx, vy};
        return;
    }
    if (steer != 0) {
        SetState(Running);
        return;
    }
    if (0.1 <= along) {
        SetState(Skidding);
        return;
    }
    mVel = {vx * kStandFriction, vy};
}

void Ninja::Launch(double x, double y) {
    if (mState == AwaitingDeath) return;
    mPos.x += x * kStep;
    mPos.y += y * kStep;
    mVel = {x * kStep, y * kStep};
    mFloorCount = 0;
    if (mState != Celebrating) SetState(Falling);
}

void Ninja::Kill(EnemyType t, double x, double y, double fx, double fy) {
    if (mState == AwaitingDeath || mState == Disabled) return;
    mDeathPos = {x, y};
    mDeathForce = {fx, fy};
    mKiller = t;
    SetState(AwaitingDeath);
}

void Ninja::Win() {
    if (mState == Disabled || mState == Celebrating || mState == AwaitingDeath || mState == Dead) return;
    SetState(Celebrating);
}

// ---- Ragdoll ---------------------------------------------------------------
// Points: 0 chest, 1 hip, 2-3 hands, 4-5 feet. When it comes apart, 6-9 are
// the freed shoulder/hip ends of the limbs.

static const double kPointR[10] = {2.49, 2.49, 1.99, 1.99, 2.99, 2.99, 2.49, 2.49, 2.49, 2.49};
static const double kPointDrag[10] = {0.99, 0.995, 0.995, 0.99, 0.99, 0.995, 0.99, 0.99, 0.995, 0.995};
static const double kStickW[5] = {0.4, 0.2, 0.26, 0.32, 0.37};
static const double kStickMin[5] = {0.8, 0.6, 0.6, 0.6, 0.6};
static const double kStickMax[5] = {30 * 0.2, 40 * 0.2, 40 * 0.2, 60 * 0.2, 60 * 0.2};
static const uint8_t kStickEnds[2][5][2] = {{{1, 0}, {0, 2}, {0, 3}, {1, 4}, {1, 5}}, {{1, 0}, {6, 2}, {7, 3}, {8, 4}, {9, 5}}};

Ragdoll::Ragdoll() {
    for (int s = 0; s < 2; s++) {
        for (int i = 0; i < 10; i++) {
            mPoints[s][i].r = kPointR[i];
            mPoints[s][i].drag = kPointDrag[i];
        }
        for (int i = 0; i < 5; i++)
            mSticks[s][i] = {kStickEnds[s][i][0], kStickEnds[s][i][1], kStickW[i], 1 - kStickW[i], kStickMax[i] * kStickMin[i], kStickMax[i]};
    }
}

void Ragdoll::Activate(const Vec2& pos, const Vec2& vel, const Vec2& hitPos, const Vec2& hitForce, const Vec2* pose, const Vec2* poseVel) {
    const double d = 0.7071067811865476 * 12;
    static const Vec2 kDefault[6] = {{0, -6}, {0, 0}, {8, -6}, {-8, -6}, {d, d}, {-d, d}};
    static const Vec2 kStill[6];
    if (!pose || !poseVel) {
        pose = kDefault;
        poseVel = kStill;
    }
    mExploded = false;
    mExplosion = 0;
    for (int i = 0; i < 6; i++) {
        Point& p = mPoints[0][i];
        p.pos = {pos.x + pose[i].x, pos.y + pose[i].y};
        p.vel = {vel.x + poseVel[i].x, vel.y + poseVel[i].y};
        const double dx = p.pos.x - hitPos.x, dy = p.pos.y - hitPos.y;
        const double near = Min(1, std::sqrt(dx * dx + dy * dy) / 12);
        const double k = 0.5 + (1 - near) * 1.5;
        p.vel.x += hitForce.x * k;
        p.vel.y += hitForce.y * k;
    }
}

void Ragdoll::Explode(Fx& fx) {
    if (mExploded) return;
    mExploded = true;
    static const uint8_t kSource[10] = {0, 1, 2, 3, 4, 5, 0, 0, 1, 1};
    for (int i = 0; i < 10; i++) {
        mPoints[1][i].pos = mPoints[0][kSource[i]].pos;
        mPoints[1][i].vel = mPoints[0][kSource[i]].vel;
    }
    mPoints[1][6].vel.x += 2;
    mPoints[1][7].vel.y += 4;
    mPoints[1][8].vel.y -= 6;
    mPoints[1][9].vel.x -= 8;
    for (int i = 6; i < 10; i++) fx.Blood(mPoints[1][i].pos.x, mPoints[1][i].pos.y, 0, 0, 3);
}

void Ragdoll::Integrate(double g) {
    for (int i = 0; i < Count(); i++) {
        Point& p = mPoints[mExploded][i];
        p.vel.x *= p.drag;
        p.vel.y *= p.drag;
        p.vel.y += g;
        p.solver = {p.pos.x + p.vel.x, p.pos.y + p.vel.y};
    }
}

void Ragdoll::SolveConstraints() {
    for (const Stick& s : mSticks[mExploded]) {
        Point &a = mPoints[mExploded][s.a], &b = mPoints[mExploded][s.b];
        const double dx = b.solver.x - a.solver.x, dy = b.solver.y - a.solver.y;
        const double len = std::sqrt(dx * dx + dy * dy);
        if (s.minLen <= len && len <= s.maxLen) continue;
        const double over = len - Max(s.minLen, Min(s.maxLen, len));
        double ux = 1, uy = 0;
        if (len != 0) {
            ux = dx / len;
            uy = dy / len;
        }
        a.solver.x -= s.w0 * -over * ux;
        a.solver.y -= s.w0 * -over * uy;
        b.solver.x += s.w1 * -over * ux;
        b.solver.y += s.w1 * -over * uy;
    }
}

void Ragdoll::CollideObjects(Sim& sim) {
    Entity* near[EntityGrid::kMaxNear];
    for (int i = 0; i < Count(); i++) {
        Point& p = mPoints[mExploded][i];
        const int count = sim.grid.Gather(p.solver, near);
        for (int k = 0; k < count; k++) {
            Contact c;
            if (near[k]->CollidePhysical(c, p.solver, p.vel, p.pos, p.r)) Respond(sim, p, c.nx, c.ny, c.pen);
        }
    }
}

void Ragdoll::CollideTiles(Sim& sim) {
    for (int i = 0; i < Count(); i++) {
        Point& p = mPoints[mExploded][i];
        Vec2 cp;
        for (int k = 0; k < 32; k++) {
            const int side = sim.segs.ClosestPoint(p.solver, p.r * 4, cp);
            if (side == 0) break;
            double dx = p.solver.x - cp.x, dy = p.solver.y - cp.y;
            const double d = std::sqrt(dx * dx + dy * dy);
            const double pen = p.r - side * d;
            if (!(pen >= 1e-7)) break;
            if (d == 0) return;
            dx /= d;
            dy /= d;
            Respond(sim, p, dx, dy, side * pen);
        }
    }
}

void Ragdoll::Respond(Sim& sim, Point& p, double nx, double ny, double pen) {
    p.solver.x += pen * nx;
    p.solver.y += pen * ny;
    double bounce = 0, friction = 0.05, shift = 0;
    const double dx = p.solver.x - p.pos.x, dy = p.solver.y - p.pos.y;
    const double into = dx * nx + dy * ny, slide = dx * -ny + dy * nx;
    if (into < 0) {
        Fx& fx = sim.fx();
        bounce = 2;
        friction = 0.15;
        shift = 1;
        if (into < -3) {
            fx.RagBlood(p.solver.x, p.solver.y, -into * nx, -into * ny);
            const double c = sim.Chance();
            fx.Sound(c < 0.33 ? Sfx::RagHard1 : c < 0.66 ? Sfx::RagHard2 : Sfx::RagHard3);
        } else {
            if (0.7 < slide * slide) fx.RagDust(p.solver, p.r, slide * -ny, slide * nx, slide * slide);
            if (into < -2) fx.Sound(sim.Chance() < 0.5 ? Sfx::RagMed1 : Sfx::RagMed2);
            else if (into < -1.2) fx.Sound(sim.Chance() < 0.5 ? Sfx::RagSoft1 : Sfx::RagSoft2);
        }
    }
    p.pos.x += shift * pen * nx + bounce * into * nx + friction * slide * -ny;
    p.pos.y += shift * pen * ny + bounce * into * ny + friction * slide * nx;
}

void Ragdoll::PostCollision(Sim& sim) {
    for (int i = 0; i < Count(); i++) {
        Point& p = mPoints[mExploded][i];
        p.vel = {p.solver.x - p.pos.x, p.solver.y - p.pos.y};
        p.pos = p.solver;
    }
    Entity* near[EntityGrid::kMaxNear];
    for (int i = 0; i < Count(); i++) {
        // Coming apart mid-loop switches to the other set of points, but this
        // point's remaining contacts still act on the old one.
        Point& p = mPoints[mExploded][i];
        const int count = sim.grid.Gather(p.pos, near);
        Vec2 out;
        for (int k = 0; k < count; k++) {
            Entity* e = near[k];
            if (!e->CollideLogical(sim, nullptr, out, p.pos, p.vel, p.pos, p.r, 0.1)) continue;
            p.vel.x += out.x;
            p.vel.y += out.y;
            if (e->type == EntityType::Mine) {
                if (!mExploded) {
                    mExplosion += sim.random.Next() * 0.6;
                    if (sim.Chance() < mExplosion) Explode(sim.fx());
                }
            } else if (e->type == EntityType::DroneZap || e->type == EntityType::DroneChaser ||
                       e->type == EntityType::FloorGuard || e->type == EntityType::Thwomp) {
                sim.fx().Sound(sim.Chance() < 0.5 ? Sfx::Zap1 : Sfx::Zap2);
            }
        }
    }
}

}  // namespace n
