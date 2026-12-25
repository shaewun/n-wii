// Cosmetic events raised by the simulation (particles, sounds). Nothing here
// may feed back into the simulation, except the ragdoll's starting pose, which
// the original also takes from the drawn animation frame.
#pragma once
#include "nmath.h"

namespace n {

enum class Sfx : uint8_t {
    Jump, Land, Gold, Explode1, Explode2, Fall, Laser, Zap1, Zap2, Shot1, Shot2,
    RagHard1, RagHard2, RagHard3, RagMed1, RagMed2, RagSoft1, RagSoft2,
};

struct Fx {
    virtual ~Fx() {}
    virtual void Sound(Sfx) {}
    virtual void Zap(double /*x*/, double /*y*/, double /*radians*/) {}
    virtual void ZapThwomp(const Vec2& /*pos*/, double /*x*/, double /*y*/, bool /*horizontal*/) {}
    virtual void Explosion(const Vec2&) {}
    virtual void LaserCharge(const Vec2&) {}
    virtual void ChainBullet(const Vec2& /*from*/, const Vec2& /*to*/) {}
    virtual void TurretBullet(const Vec2& /*from*/, const Vec2& /*to*/) {}
    virtual void RocketSmoke(const Vec2&, double /*radians*/) {}
    virtual void Blood(double /*x*/, double /*y*/, double /*vx*/, double /*vy*/, int /*count*/) {}
    virtual void RagBlood(double /*x*/, double /*y*/, double /*vx*/, double /*vy*/) {}
    virtual void RagDust(const Vec2&, double /*r*/, double /*vx*/, double /*vy*/, double /*amount*/) {}
    virtual void JumpDust(double /*x*/, double /*y*/, double /*degrees*/) {}
    virtual void WallDust(const Vec2&, double /*r*/, const Vec2& /*normal*/, double /*speed*/) {}
    virtual void LandDust(double /*x*/, double /*y*/, double /*degrees*/, double /*speed*/) {}
    virtual void FloorDust(const Vec2&, double /*r*/, const Vec2& /*normal*/, double /*degrees*/, int /*dir*/, double /*speed*/) {}
    // Offsets/velocities of the six ragdoll points for this player's current
    // animation frame. Return false to use the default pose.
    virtual bool NinjaPose(int /*player*/, Vec2 /*pos*/[6], Vec2 /*vel*/[6]) { return false; }
};

}  // namespace n
