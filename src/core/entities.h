#pragma once
#include <memory>
#include "collide.h"
#include "fx.h"

namespace n {

class Sim;
class Ninja;

enum EnemyType {      // what killed the player
    ENEMY_SUICIDE = 0, ENEMY_FALL, ENEMY_CRUSH, ENEMY_TIME, ENEMY_ZAP, ENEMY_CHAINGUN,
    ENEMY_LASER, ENEMY_TURRET, ENEMY_ROCKET, ENEMY_FLOORGUARD, ENEMY_THWOMP, ENEMY_MINE,
};

enum class EntityType : uint8_t {
    Gold, Mine, Launchpad, ExitDoor, ExitSwitch, Oneway, BounceBlock, Door, Thwomp, FloorGuard,
    DroneZap, DroneChaser, DroneLaser, DroneChaingun, Turret, Rocket,
};

struct Contact { double pen = 0, nx = 0, ny = 0; bool hard = true; };

struct Entity {
    const EntityType type;
    int cell = -1;                 // EntityGrid cell, -1 when not in the grid
    Vec2 pos;

    Entity(EntityType t, double x, double y) : type(t) { pos.x = x; pos.y = y; }
    virtual ~Entity() {}

    // Solid contact with a circle; velocity and last position decide one-ways.
    virtual bool CollidePhysical(Contact&, const Vec2& /*p*/, const Vec2& /*vel*/, const Vec2& /*oldPos*/, double /*r*/) { return false; }
    // Everything else touching means. player is null for a ragdoll part. True
    // means `out` was set: a wall normal for players, a shove for ragdolls.
    virtual bool CollideLogical(Sim&, Ninja* /*player*/, Vec2& /*out*/, const Vec2& /*p*/, const Vec2& /*vel*/, const Vec2& /*oldPos*/, double /*r*/, double /*margin*/) { return false; }
    virtual void Move(Sim&) {}
    virtual void Think(Sim&) {}
};

class EntityGrid : public GridIndex<kCols, kRows> {
public:
    static constexpr int kMaxNear = 1024;
    void Clear() { for (auto& c : mCells) c.clear(); }
    void Add(const Vec2& p, Entity* e);
    void Remove(Entity* e);
    void Move(const Vec2& p, Entity* e);
    // The nine cells around p, columns outer. Cells beyond the border repeat,
    // as in the original.
    int Gather(const Vec2& p, Entity** out) const;
private:
    static int CellAt(const Vec2& p) { return At(FloorInt(p.x / kCell), FloorInt(p.y / kCell)); }
    std::vector<Entity*> mCells[kCells];
};

struct Gold : Entity {
    bool collected = false;
    Gold(double x, double y) : Entity(EntityType::Gold, x, y) {}
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
};

struct Mine : Entity {
    bool exploded = false;
    Mine(double x, double y) : Entity(EntityType::Mine, x, y) {}
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
};

struct Launchpad : Entity {
    Vec2 normal;
    bool fired = false;            // set on use, cleared by the view
    Launchpad(double x, double y, Vec2 n) : Entity(EntityType::Launchpad, x, y), normal(n) {}
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
};

struct ExitDoor : Entity {
    bool open = false;
    ExitDoor(double x, double y) : Entity(EntityType::ExitDoor, x, y) {}
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
};

struct ExitSwitch : Entity {
    ExitDoor* door;
    ExitSwitch(double x, double y, ExitDoor* d) : Entity(EntityType::ExitSwitch, x, y), door(d) {}
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
};

struct Oneway : Entity {
    Vec2 normal;
    Oneway(double x, double y, Vec2 n) : Entity(EntityType::Oneway, x, y), normal(n) {}
    bool CollidePhysical(Contact&, const Vec2&, const Vec2&, const Vec2&, double) override;
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
private:
    double Penetration(const Vec2& p, const Vec2& vel, const Vec2& old, double r, double margin) const;
};

struct BounceBlock : Entity {
    static constexpr double kRadius = 0.8 * 12;
    Vec2 vel, anchor;
    bool sleeping = true;
    BounceBlock(double x, double y) : Entity(EntityType::BounceBlock, x, y), anchor(pos) {}
    bool CollidePhysical(Contact&, const Vec2&, const Vec2&, const Vec2&, double) override;
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
    void Move(Sim&) override;
};

struct Door : Entity {             // pos is the trigger (the door or its switch)
    enum Kind : uint8_t { Regular, Locked, Trap } kind;
    Segment seg;
    int id, segCell, edgeCells[2];
    bool horizontal;               // blocks horizontal movement (door is upright)
    bool open;
    int closeTimer = 0;
    Door(Kind k, int id, const Segment& s, int segCell, int edge0, int edge1, bool horizontal, double tx, double ty);
    void Spawn(Sim&);
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
    void Think(Sim&) override;
private:
    void SetOpen(Sim&, bool);
    void AddToWorld(Sim&);
};

struct Thwomp : Entity {
    static constexpr double kRadius = 12 * (3.0 / 4.0);
    Vec2 anchor;
    int state = 0;                 // 0 waiting, 1 falling, -1 rising
    int dir;
    bool horizontal;
    Thwomp(double x, double y, int d, bool h) : Entity(EntityType::Thwomp, x, y), anchor(pos), dir(d), horizontal(h) {}
    bool CollidePhysical(Contact&, const Vec2&, const Vec2&, const Vec2&, double) override;
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
    void Move(Sim&) override;
    void Think(Sim&) override;
};

struct FloorGuard : Entity {
    int state = 0;                 // direction of travel
    FloorGuard(double x, double y) : Entity(EntityType::FloorGuard, x, y) {}
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
    void Move(Sim&) override;
    void Think(Sim&) override;
};

struct Drone : Entity {            // base; also the plain zap drone
    static constexpr double kRadius = 12 * (3.0 / 4.0);
    double speed, orn;
    Vec2 goal;
    int facing, moveType;          // facing: 0 right, 1 down, 2 left, 3 up
    Drone(EntityType t, double x, double y, double speed, int facing, int moveType);
    void Move(Sim&) override;
protected:
    virtual bool ChooseNext(Sim&);
    bool TestDir(const EdgeGrid&, int dir, Vec2& goal) const;
};

struct ZapDrone : Drone {
    ZapDrone(double x, double y, int facing, int moveType, EntityType t = EntityType::DroneZap);
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
};

struct ChaserDrone : ZapDrone {
    bool chasing = false, startedChasing = false;   // second flag cleared by the view
    ChaserDrone(double x, double y, int facing, int moveType);
protected:
    bool ChooseNext(Sim&) override;
private:
    double mSpeedRegular, mSpeedChasing;
    int mOldChaseDir = -1;
};

struct ShooterDrone : Drone {
    enum State : uint8_t { Idle, Prefiring, Firing, Postfiring } state = Idle;
    int target = -1;
    ShooterDrone(EntityType t, double x, double y, double speed, int facing, int moveType, int pre, int post);
    void Move(Sim&) override;
    void Think(Sim&) override;
protected:
    virtual void StartPrefiring(Sim&, const Vec2& /*targetPos*/) {}
    virtual void UpdatePrefiring(Sim&, const Vec2& /*targetPos*/) {}
    virtual void StartFiring(Sim&, const Vec2& /*targetPos*/, const Vec2& /*targetVel*/) {}
    virtual bool UpdateFiring(Sim&) { return true; }
private:
    void BeginPrefiring(Sim&, int player);
    void BeginPostfiring() { mTimer = 0; state = Postfiring; }
    int mPre, mPost, mTimer = 0;
};

struct LaserDrone : ShooterDrone {
    static constexpr int kDuration = 80;   // not scaled by tick rate in v2.0
    Vec2 dir, hit, hitNormal;
    int timer = 0;
    LaserDrone(double x, double y, int facing, int moveType);
protected:
    void StartPrefiring(Sim&, const Vec2&) override;
    void UpdatePrefiring(Sim&, const Vec2&) override;
    void StartFiring(Sim&, const Vec2&, const Vec2&) override { timer = 0; }
    bool UpdateFiring(Sim&) override;
};

struct ChaingunDrone : ShooterDrone {
    ChaingunDrone(double x, double y, int facing, int moveType);
protected:
    void UpdatePrefiring(Sim&, const Vec2&) override;
    void StartFiring(Sim&, const Vec2&, const Vec2&) override;
    bool UpdateFiring(Sim&) override;
private:
    Vec2 mDir, mSweep;
    int mCount = 0, mTimer2 = 0;
};

struct Turret : Entity {
    enum State : uint8_t { Idle, Targetting, Prefire, Postfire } state = Idle;
    Vec2 aim;
    int region = 0, target = -1;
    bool fired = false;            // cleared by the view
    Turret(double x, double y) : Entity(EntityType::Turret, x, y), aim(pos) {}
    void Think(Sim&) override;
private:
    bool TargetVisible(Sim&) const;
    void Fire(Sim&);
    double mTimer = 0;
};

struct Rocket : Entity {           // pos is the launcher
    enum State : uint8_t { Idle, Prefire, Homing } state = Idle, prevState = Idle;
    Vec2 rocket, dir;
    int target = -1;
    Rocket(double x, double y) : Entity(EntityType::Rocket, x, y), rocket(pos) { dir.x = 1; }
    bool CollideLogical(Sim&, Ninja*, Vec2&, const Vec2&, const Vec2&, const Vec2&, double, double) override;
    void Think(Sim&) override;
private:
    void Explode(Sim&);
    double mSpeed = 0, mAccel = 0, mTimer = 0;
};

}  // namespace n
