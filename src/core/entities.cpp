#include "sim.h"

namespace n {

// ---- EntityGrid ------------------------------------------------------------

void EntityGrid::Add(const Vec2& p, Entity* e) {
    if (e->cell != -1) return;
    e->cell = CellAt(p);
    mCells[e->cell].push_back(e);
}

void EntityGrid::Remove(Entity* e) {
    if (e->cell == -1) return;
    auto& c = mCells[e->cell];
    for (size_t i = 0; i < c.size(); i++)
        if (c[i] == e) {
            c.erase(c.begin() + i);
            break;
        }
    e->cell = -1;
}

void EntityGrid::Move(const Vec2& p, Entity* e) {
    if (e->cell == -1 || e->cell == CellAt(p)) return;
    Remove(e);
    Add(p, e);
}

int EntityGrid::Gather(const Vec2& p, Entity** out) const {
    int cx = FloorInt(p.x / kCell), cy = FloorInt(p.y / kCell), count = 0;
    for (int dx = -1; dx < 2; dx++)
        for (int dy = -1; dy < 2; dy++)
            for (Entity* e : mCells[At(cx + dx, cy + dy)])
                if (count < kMaxNear) out[count++] = e;
    return count;
}

// ---- pickups, triggers -----------------------------------------------------

bool Gold::CollideLogical(Sim& sim, Ninja* player, Vec2&, const Vec2& p, const Vec2&, const Vec2&, double r, double) {
    if (player && OverlapCircles(pos, 6, p, r) && sim.GoldReached(*player)) {
        collected = true;
        sim.grid.Remove(this);
        sim.fx().Sound(Sfx::Gold);
    }
    return false;
}

bool Mine::CollideLogical(Sim& sim, Ninja* player, Vec2& out, const Vec2& p, const Vec2&, const Vec2&, double r, double) {
    if (!OverlapCircles(pos, 12 * (1.0 / 3.0), p, r)) return false;
    sim.fx().Explosion(pos);
    exploded = true;
    sim.grid.Remove(this);
    double dx = p.x - pos.x, dy = p.y - pos.y;
    double d = std::sqrt(dx * dx + dy * dy);
    dx /= d;
    dy /= d;
    if (!player) {
        out = {dx * 16, dy * 16};
        return true;
    }
    sim.Kill(*player, ENEMY_MINE, p.x - dx * r, p.y - dy * r, dx * 16, dy * 16);
    return false;
}

bool Launchpad::CollideLogical(Sim&, Ninja* player, Vec2& out, const Vec2& p, const Vec2&, const Vec2&, double r, double) {
    if (!OverlapCircles(pos, 6, p, r)) return false;
    double dx = pos.x - (p.x - normal.x * r);
    double dy = pos.y - (p.y - normal.y * r);
    if (!(-0.1 <= normal.x * dx + normal.y * dy)) return false;
    double boost = 1;
    if (normal.y < 0) boost += std::fabs(normal.y);
    fired = true;
    if (!player) {
        out = {normal.x * 12, normal.y * 12};
        return true;
    }
    const double strength = 12 * (3.0 / 7.0);
    player->Launch(normal.x * strength, normal.y * strength * boost);
    return false;
}

bool ExitDoor::CollideLogical(Sim& sim, Ninja* player, Vec2&, const Vec2& p, const Vec2&, const Vec2&, double r, double) {
    if (player && OverlapCircles(pos, 12, p, r)) sim.ExitReached();
    return false;
}

bool ExitSwitch::CollideLogical(Sim& sim, Ninja* player, Vec2&, const Vec2& p, const Vec2&, const Vec2&, double r, double) {
    if (player && OverlapCircles(pos, 6, p, r)) {
        door->open = true;
        sim.grid.Add(door->pos, door);
        sim.grid.Remove(this);
    }
    return false;
}

// ---- platforms and blocks --------------------------------------------------

double Oneway::Penetration(const Vec2& p, const Vec2& vel, const Vec2& old, double r, double margin) const {
    double dx = p.x - pos.x, dy = p.y - pos.y;
    if (!(0 < 12 + r - std::fabs(-normal.y * dx + normal.x * dy))) return -1;
    if (!(0 < r + margin - std::fabs(normal.x * dx + normal.y * dy))) return -1;
    if (!(normal.x * vel.x + normal.y * vel.y <= 0)) return -1;
    double ox = old.x - pos.x, oy = old.y - pos.y;
    if (!(r - (normal.x * ox + normal.y * oy) <= 1.1)) return -1;
    double pen = r - (normal.x * dx + normal.y * dy);
    return pen < 0 ? -1 : pen;
}

bool Oneway::CollidePhysical(Contact& c, const Vec2& p, const Vec2& vel, const Vec2& old, double r) {
    double pen = Penetration(p, vel, old, r, 0);
    if (!(pen >= 0)) return false;
    c = {pen, normal.x, normal.y, true};
    return true;
}

bool Oneway::CollideLogical(Sim&, Ninja* player, Vec2& out, const Vec2& p, const Vec2& vel, const Vec2& old, double r, double margin) {
    if (!player || !(Penetration(p, vel, old, r, margin) >= 0)) return false;
    out = normal;
    return true;
}

bool BounceBlock::CollidePhysical(Contact& c, const Vec2& p, const Vec2&, const Vec2&, double r) {
    const double mass = 0.2;
    Vec2 n;
    double pen = PenetrationSquareVsPoint(pos, kRadius + r, p, n);
    if (pen == 0) return false;
    double push = (1 - mass) * pen;
    pos.x -= push * n.x;
    vel.x -= push * n.x;
    pos.y -= push * n.y;
    vel.y -= push * n.y;
    c = {mass * pen, n.x, n.y, false};
    return true;
}

bool BounceBlock::CollideLogical(Sim&, Ninja* player, Vec2& out, const Vec2& p, const Vec2&, const Vec2&, double r, double margin) {
    if (!player) return false;
    Vec2 n;
    if (PenetrationSquareVsPoint(pos, margin + kRadius + r, p, n) == 0) return false;
    out = n;
    return true;
}

void BounceBlock::Move(Sim& sim) {
    // The original's sleep test in Think() is dead code (nothing ever wakes a
    // block, and blocks start asleep), so it is left out.
    const double stiff = 0.05 * kStep * kStep, damp = 0.98;
    vel.x *= damp;
    vel.y *= damp;
    pos.x += vel.x;
    pos.y += vel.y;
    double dx = anchor.x - pos.x, dy = anchor.y - pos.y;
    dx *= stiff;
    dy *= stiff;
    pos.x += dx;
    pos.y += dy;
    vel.x += dx;
    vel.y += dy;
    sim.grid.Move(pos, this);
}

// ---- doors -----------------------------------------------------------------

Door::Door(Kind k, int id_, const Segment& s, int sc, int e0, int e1, bool h, double tx, double ty)
    : Entity(EntityType::Door, tx, ty), kind(k), seg(s), id(id_), segCell(sc), edgeCells{e0, e1}, horizontal(h), open(k == Trap) {}

void Door::Spawn(Sim& sim) {
    if (!open) AddToWorld(sim);
    sim.grid.Add(pos, this);
}

void Door::AddToWorld(Sim& sim) {
    sim.segs.DoorAdd(segCell, seg, id);
    for (int c : edgeCells) sim.edges.DoorChange(c, horizontal, 1);
}

void Door::SetOpen(Sim& sim, bool o) {
    if (open == o) return;
    open = o;
    if (!open) {
        AddToWorld(sim);
        return;
    }
    sim.segs.DoorRemove(segCell, id);
    for (int c : edgeCells) sim.edges.DoorChange(c, horizontal, -1);
}

bool Door::CollideLogical(Sim& sim, Ninja* player, Vec2&, const Vec2& p, const Vec2&, const Vec2&, double r, double) {
    const double trigger = kind == Regular ? 12 * (5.0 / 6.0) : 12 * (5.0 / 12.0);
    if (!player || !OverlapCircles(pos, trigger, p, r)) return false;
    if (kind == Regular) {
        closeTimer = 0;
        SetOpen(sim, true);
    } else {
        sim.grid.Remove(this);
        SetOpen(sim, kind == Locked);
    }
    return false;
}

void Door::Think(Sim& sim) {
    // The 5-tick close delay is not scaled by tick rate in v2.0.
    if (kind == Regular && open && ++closeTimer > 5) SetOpen(sim, false);
}

// ---- thwomp ----------------------------------------------------------------

bool Thwomp::CollidePhysical(Contact& c, const Vec2& p, const Vec2&, const Vec2&, double r) {
    Vec2 n;
    double pen = PenetrationSquareVsPoint(pos, kRadius + r, p, n);
    if (pen == 0) return false;
    c = {pen, n.x, n.y, false};
    return true;
}

bool Thwomp::CollideLogical(Sim& sim, Ninja* player, Vec2& out, const Vec2& p, const Vec2&, const Vec2&, double r, double) {
    Vec2 n;
    if (PenetrationSquareVsPoint(pos, 0.1 + kRadius + r, p, n) == 0) return false;
    if ((horizontal ? n.x : n.y) * dir > 0) {              // the electric face
        sim.fx().ZapThwomp(pos, horizontal ? kRadius * dir : kRadius, horizontal ? kRadius : kRadius * dir, horizontal);
        if (!player) {
            out = {n.x * 8, n.y * 8 - 4};
            return true;
        }
        sim.Kill(*player, ENEMY_THWOMP, p.x - n.x * r, p.y - n.y * r, n.x * 8, n.y * 8 - 4);
        return false;
    }
    if (!player) return false;
    out = n;
    return true;
}

void Thwomp::Think(Sim& sim) {
    if (state != 0) return;
    const EdgeGrid& g = sim.edges;
    for (int i = 0; i < sim.playerCount(); i++) {
        const Ninja& pl = sim.player(i);
        if (pl.dead()) continue;
        const Vec2& p = pl.pos();
        const double range = 2 * (kRadius + Ninja::kRadius);
        int from, to, at;
        if (horizontal) {
            if (!(std::fabs(p.y - pos.y) < range)) continue;
            from = g.Coord(pos.x - dir * kRadius);
            to = g.SweepHorizontal(g.Coord(pos.y - kRadius), g.Coord(pos.y + kRadius), from, dir);
            at = g.Coord(p.x);
        } else {
            if (!(std::fabs(p.x - pos.x) < range)) continue;
            from = g.Coord(pos.y - dir * kRadius);
            to = g.SweepVertical(g.Coord(pos.x - kRadius), g.Coord(pos.x + kRadius), from, dir);
            at = g.Coord(p.y);
        }
        if (at >= IMin(from, to) && at <= IMax(from, to)) {
            state = 1;
            return;
        }
    }
}

void Thwomp::Move(Sim& sim) {
    if (state == 0) return;
    const EdgeGrid& g = sim.edges;
    const int d = dir * state;
    const double lead = d * kRadius;
    const double speed = state == -1 ? 12 * (1.0 / 7.0) * kStep : 12 * (5.0 / 14.0) * kStep;
    double& along = horizontal ? pos.x : pos.y;
    const double across = horizontal ? pos.y : pos.x;
    const double home = horizontal ? anchor.x : anchor.y;
    double next = along + d * speed;
    if (state == -1 && (along - home) * (next - home) <= 0) next = home;
    const int from = g.Coord(along + lead), to = g.Coord(next + lead);
    if (from != to) {
        const int a = g.Coord(across - kRadius), b = g.Coord(across + kRadius);
        if (!(horizontal ? g.IsEmptyColumn(from, a, b, d) : g.IsEmptyRow(from, a, b, d))) {
            state = -1;
            return;
        }
    }
    along = next;
    sim.grid.Move(pos, this);
    if (state == -1 && along == home) state = 0;
}

// ---- floor guard -----------------------------------------------------------

// Shared by everything that electrocutes on touch.
static bool ZapTouch(Sim& sim, Ninja* player, Vec2& out, const Vec2& pos, double er, const Vec2& p, double r, EnemyType t, double force, double lift) {
    if (!OverlapCircles(pos, er, p, r)) return false;
    double dx = p.x - pos.x, dy = p.y - pos.y;
    double d = std::sqrt(dx * dx + dy * dy);
    dx /= d;
    dy /= d;
    sim.fx().Zap(pos.x + dx * er, pos.y + dy * er, std::atan2(dy, dx));
    if (!player) {
        out = {dx * force, dy * force - lift};
        return true;
    }
    sim.Kill(*player, t, p.x - dx * r, p.y - dy * r, dx * force, dy * force - lift);
    return false;
}

bool FloorGuard::CollideLogical(Sim& sim, Ninja* player, Vec2& out, const Vec2& p, const Vec2&, const Vec2&, double r, double) {
    return ZapTouch(sim, player, out, pos, 6, p, r, ENEMY_FLOORGUARD, 10, 0);
}

void FloorGuard::Think(Sim& sim) {
    if (state != 0) return;
    const EdgeGrid& g = sim.edges;
    for (int i = 0; i < sim.playerCount(); i++) {
        const Ninja& pl = sim.player(i);
        if (pl.dead()) continue;
        const Vec2& p = pl.pos();
        const double bottom = pos.y + 6;
        if (!(p.y >= bottom - 24 && p.y <= bottom)) continue;
        const int row = g.Coord(pos.y);
        if (g.ScanHorizontal(row, row, g.Coord(pos.x), g.Coord(p.x))) {
            state = p.x < pos.x ? -1 : 1;
            return;
        }
    }
}

void FloorGuard::Move(Sim& sim) {
    if (state == 0) return;
    const EdgeGrid& g = sim.edges;
    double next = pos.x + state * (12 * (3.0 / 7.0) * kStep);
    const double lead = state * 6.0;
    const int from = g.Coord(pos.x + lead), to = g.Coord(next + lead);
    if (from != to) {
        const int row = g.Coord(pos.y);
        if (!g.IsEmpty(from, row, state, 0) || !g.IsSolidIgnoringDoors(to, row, 0, 1)) {
            next = g.EdgeToWorld(from, state) - state * (6 + 0.01);
            state = 0;
        }
    }
    pos.x = next;
    sim.grid.Move(pos, this);
}

// ---- drones ----------------------------------------------------------------

static const int kDirX[4] = {1, 0, -1, 0}, kDirY[4] = {0, 1, 0, -1};
// Turns to try, in order, for: surface CW, surface CCW, wander CW, wander CCW.
static const int kMoveList[4][4] = {{1, 0, 3, 2}, {3, 0, 1, 2}, {0, 1, 3, 2}, {0, 3, 1, 2}};
static double DirAngle(int d) { return d * 0.5 * kPi; }

Drone::Drone(EntityType t, double x, double y, double s, int f, int m)
    : Entity(t, x, y), speed(s), orn(DirAngle(f)), goal(pos), facing(f), moveType(m) {}

void Drone::Move(Sim& sim) {
    const double vx = kDirX[facing] * speed, vy = kDirY[facing] * speed;
    const double gx = goal.x - pos.x, gy = goal.y - pos.y;
    const double nx = goal.x - (pos.x + vx), ny = goal.y - (pos.y + vy);
    const double dist = std::sqrt(gx * gx + gy * gy);
    if (dist < 0.000001 || gx * nx + gy * ny < 0) {        // reaches the goal this tick
        pos = goal;
        if (ChooseNext(sim)) {
            const double left = Max(0, speed - dist);
            pos.x += kDirX[facing] * left;
            pos.y += kDirY[facing] * left;
        }
    } else {
        pos.x += vx;
        pos.y += vy;
    }
    sim.grid.Move(pos, this);
    orn = WrapAnglePos(orn + 0.3 * WrapAngleShortest(DirAngle(facing) - orn));
}

bool Drone::ChooseNext(Sim& sim) {
    for (int i = 0; i < 4; i++) {
        const int d = (facing + kMoveList[moveType][i]) % 4;
        if (TestDir(sim.edges, d, goal)) {
            facing = d;
            return true;
        }
    }
    return false;
}

bool Drone::TestDir(const EdgeGrid& g, int d, Vec2& out) const {
    const int dx = kDirX[d], dy = kDirY[d];
    const double nx = pos.x + dx * 24.0, ny = pos.y + dy * 24.0;
    if (dy == 0) {
        if (!g.ScanHorizontalDir(g.Coord(pos.y - kRadius), g.Coord(pos.y + kRadius),
                                 g.Coord(pos.x + dx * kRadius), g.Coord(nx + dx * kRadius), dx)) return false;
    } else {
        if (!g.ScanVerticalDir(g.Coord(pos.x - kRadius), g.Coord(pos.x + kRadius),
                               g.Coord(pos.y + dy * kRadius), g.Coord(ny + dy * kRadius), dy)) return false;
    }
    out = {nx, ny};
    return true;
}

static constexpr double kDroneSpeed = 12 * (1.0 / 14.0);

ZapDrone::ZapDrone(double x, double y, int f, int m, EntityType t) : Drone(t, x, y, kDroneSpeed * 2 * kStep, f, m) {}

bool ZapDrone::CollideLogical(Sim& sim, Ninja* player, Vec2& out, const Vec2& p, const Vec2&, const Vec2&, double r, double) {
    return ZapTouch(sim, player, out, pos, kRadius, p, r, ENEMY_ZAP, 12, 4);
}

ChaserDrone::ChaserDrone(double x, double y, int f, int m)
    : ZapDrone(x, y, f, m, EntityType::DroneChaser), mSpeedRegular(speed), mSpeedChasing(speed * 2) {}

bool ChaserDrone::ChooseNext(Sim& sim) {
    const EdgeGrid& g = sim.edges;
    if (chasing) {
        if (TestDir(g, facing, goal)) return true;
        mOldChaseDir = facing;
        facing = (facing - kMoveList[moveType][0] + 4) % 4;
        speed = mSpeedRegular;
        chasing = false;
    }
    int look = facing;
    if (mOldChaseDir != -1) {
        look = mOldChaseDir;
        mOldChaseDir = -1;
    }
    for (int i = 0; i < sim.playerCount(); i++) {
        const Ninja& pl = sim.player(i);
        if (pl.dead()) continue;
        const Vec2& p = pl.pos();
        for (int k = -1; k <= 1; k++) {
            const int d = (look + k + 4) % 4, dx = kDirX[d], dy = kDirY[d];
            const double ox = p.x - pos.x, oy = p.y - pos.y;
            if (!(dx * ox + dy * oy > 0) || !(std::fabs(-dy * ox + dx * oy) <= 12)) continue;
            const int cx = g.Coord(pos.x), cy = g.Coord(pos.y), dir = d >= 2 ? -1 : 1;
            int from, to, at;
            if (d % 2 == 0) {
                from = cx;
                to = g.SweepHorizontal(cy, cy, cx, dir);
                at = g.Coord(p.x);
            } else {
                from = cy;
                to = g.SweepVertical(cx, cx, cy, dir);
                at = g.Coord(p.y);
            }
            if (at < IMin(from, to) || at > IMax(from, to)) continue;
            if (TestDir(g, d, goal)) {
                facing = d;
                speed = mSpeedChasing;
                chasing = startedChasing = true;
                return true;
            }
        }
    }
    return Drone::ChooseNext(sim);
}

ShooterDrone::ShooterDrone(EntityType t, double x, double y, double s, int f, int m, int pre, int post)
    : Drone(t, x, y, s, f, m), mPre(pre), mPost(post) {}

void ShooterDrone::Move(Sim& sim) {
    if (state == Idle) Drone::Move(sim);
}

void ShooterDrone::BeginPrefiring(Sim& sim, int player) {
    mTimer = 0;
    state = Prefiring;
    target = player;
    StartPrefiring(sim, sim.player(player).pos());
}

void ShooterDrone::Think(Sim& sim) {
    switch (state) {
    case Idle: {
        int t = sim.FindTarget(pos);
        if (t >= 0) BeginPrefiring(sim, t);
        break;
    }
    case Prefiring: {
        Ninja& p = sim.player(target);
        if (p.dead()) {
            BeginPostfiring();
            break;
        }
        UpdatePrefiring(sim, p.pos());
        if (mPre <= ++mTimer) {
            state = Firing;
            StartFiring(sim, p.pos(), p.vel());
        }
        break;
    }
    case Firing:
        if (UpdateFiring(sim)) BeginPostfiring();
        break;
    case Postfiring:
        if (mPost > ++mTimer) break;
        for (int i = 0; i < sim.playerCount(); i++) {
            const Ninja& p = sim.player(i);
            if (!p.dead() && sim.segs.CanSee(pos, p.pos(), Ninja::kRadius)) {
                BeginPrefiring(sim, i);
                return;
            }
        }
        state = Idle;
        target = -1;
        break;
    }
}

LaserDrone::LaserDrone(double x, double y, int f, int m)
    : ShooterDrone(EntityType::DroneLaser, x, y, kDroneSpeed * 0.5 * kStep, f, m, int(30 * kTime), int(40 * kTime)) {}

void LaserDrone::StartPrefiring(Sim& sim, const Vec2& t) {
    dir = {t.x - pos.x, t.y - pos.y};
    const double d = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (d != 0) {
        dir.x /= d;
        dir.y /= d;
    }
    sim.segs.Raycast(pos.x, pos.y, dir.x, dir.y, hit, hitNormal);
}

void LaserDrone::UpdatePrefiring(Sim& sim, const Vec2&) {
    sim.segs.Raycast(pos.x, pos.y, dir.x, dir.y, hit, hitNormal);
    sim.fx().LaserCharge(pos);
}

bool LaserDrone::UpdateFiring(Sim& sim) {
    const double len = sim.segs.Raycast(pos.x, pos.y, dir.x, dir.y, hit, hitNormal);
    sim.fx().LaserCharge(pos);
    for (int i = 0; i < sim.playerCount(); i++) {
        Ninja& pl = sim.player(i);
        if (pl.dead() || !OverlapCircleVsSegment(pl.pos(), Ninja::kRadius, pos, hit, len)) continue;
        const double t = dir.x * (pl.pos().x - pos.x) + dir.y * (pl.pos().y - pos.y);
        sim.Kill(pl, ENEMY_LASER, pos.x + t * dir.x, pos.y + t * dir.y, dir.x * 6, dir.y * 6);
    }
    return kDuration <= ++timer;
}

ChaingunDrone::ChaingunDrone(double x, double y, int f, int m)
    : ShooterDrone(EntityType::DroneChaingun, x, y, kDroneSpeed * 0.75 * kStep, f, m, int(35 * kTime), int(60 * kTime)) {}

void ChaingunDrone::UpdatePrefiring(Sim&, const Vec2& t) {
    orn += 0.2 * WrapAngleShortest(std::atan2(t.y - pos.y, t.x - pos.x) - orn);
}

void ChaingunDrone::StartFiring(Sim&, const Vec2& t, const Vec2& tv) {
    mCount = mTimer2 = 0;
    mSweep = {0, 0};
    const double dx = t.x - pos.x, dy = t.y - pos.y;
    double d = std::sqrt(dx * dx + dy * dy);
    if (d == 0) {
        d = tv.Len();
        if (d == 0) mDir = {1, 0};
        else mDir = {tv.x / d, tv.y / d};
        return;
    }
    mDir = {dx / d, dy / d};
    if (-mDir.y * tv.x + mDir.x * tv.y < 0) mSweep = {mDir.y, -mDir.x};
    else mSweep = {-mDir.y, mDir.x};
}

bool ChaingunDrone::UpdateFiring(Sim& sim) {
    const int kMaxBullets = 6;
    const double kSpread = 0.3;
    if (!(6 * kTime <= ++mTimer2)) return false;
    mTimer2 = 0;
    if (kMaxBullets < mCount) return true;
    ++mCount;
    const double s = (double(mCount) / kMaxBullets - 0.5) * kSpread;
    double dx = mDir.x + s * mSweep.x, dy = mDir.y + s * mSweep.y;
    const double d = std::sqrt(dx * dx + dy * dy);
    dx /= d;
    dy /= d;
    orn = std::atan2(dy, dx);
    Vec2 hit, normal;
    const double len = sim.segs.Raycast(pos.x, pos.y, dx, dy, hit, normal);
    sim.fx().ChainBullet(pos, hit);
    for (int i = 0; i < sim.playerCount(); i++) {
        Ninja& pl = sim.player(i);
        if (pl.dead() || !OverlapCircleVsSegment(pl.pos(), Ninja::kRadius, pos, hit, len)) continue;
        const double t = dx * (pl.pos().x - pos.x) + dy * (pl.pos().y - pos.y);
        hit = {pos.x + t * dx, pos.y + t * dy};
        sim.Kill(pl, ENEMY_CHAINGUN, hit.x, hit.y, dx * 5, dy * 5);
    }
    return false;
}

// ---- turret ----------------------------------------------------------------

bool Turret::TargetVisible(Sim& sim) const {
    const Ninja& p = sim.player(target);
    return !p.dead() && sim.segs.CanSee(pos, p.pos(), Ninja::kRadius);
}

void Turret::Fire(Sim& sim) {
    double dx = aim.x - pos.x, dy = aim.y - pos.y;
    const double d = std::sqrt(dx * dx + dy * dy);
    dx /= d;
    dy /= d;
    Vec2 hit, normal;
    const double len = sim.segs.Raycast(pos.x, pos.y, dx, dy, hit, normal);
    for (int i = 0; i < sim.playerCount(); i++) {
        Ninja& pl = sim.player(i);
        if (pl.dead() || !OverlapCircleVsSegment(pl.pos(), Ninja::kRadius, pos, hit, len)) continue;
        const double t = dx * (pl.pos().x - pos.x) + dy * (pl.pos().y - pos.y);
        hit = {pos.x + t * dx, pos.y + t * dy};
        sim.Kill(pl, ENEMY_TURRET, hit.x, hit.y, dx * 8, dy * 8);
    }
    sim.fx().TurretBullet(pos, hit);
    fired = true;
}

void Turret::Think(Sim& sim) {
    switch (state) {
    case Idle: {
        const int t = sim.FindTarget(pos);
        if (t >= 0) {
            aim = pos;
            mTimer = 0;
            state = Targetting;
            target = t;
        }
        break;
    }
    case Targetting: {
        if (!TargetVisible(sim)) {
            state = Idle;
            target = -1;
            break;
        }
        static const double kThreshold2[3] = {9216, 1764, 576};
        static const double kAimSpeed[4] = {0.03 * kStep, 0.035 * kStep, 0.05 * kStep, 0.05 * kStep};
        static const double kTimerStep[4] = {0, 0.5, 1.5, 3.5};
        const Ninja& p = sim.player(target);
        const double dx = p.pos().x + p.vel().x * kTime - aim.x;
        const double dy = p.pos().y + p.vel().y * kTime - aim.y;
        const double d2 = dx * dx + dy * dy;
        region = 0;
        while (region < 3 && !(d2 > kThreshold2[region])) region++;
        mTimer += kTimerStep[region];
        aim.x += kAimSpeed[region] * dx;
        aim.y += kAimSpeed[region] * dy;
        if (60 * kTime < mTimer) {
            mTimer = 0;
            state = Prefire;
        }
        break;
    }
    case Prefire:
        if (!(10 * kTime <= ++mTimer)) break;
        if (!sim.player(target).dead()) Fire(sim);
        mTimer = 0;
        state = Postfire;
        break;
    case Postfire:
        if (!(10 * kTime <= ++mTimer)) break;
        if (TargetVisible(sim)) {
            mTimer = 0;
            state = Targetting;
        } else {
            state = Idle;
            target = -1;
        }
        break;
    }
}

// ---- rocket ----------------------------------------------------------------

void Rocket::Explode(Sim& sim) {
    sim.grid.Remove(this);
    state = Idle;
    target = -1;
    sim.fx().Explosion(rocket);
}

bool Rocket::CollideLogical(Sim& sim, Ninja* player, Vec2& out, const Vec2& p, const Vec2&, const Vec2&, double r, double) {
    if (state != Homing || !OverlapCircles(rocket, 0, p, r)) return false;
    Explode(sim);
    const double dx = p.x - rocket.x, dy = p.y - rocket.y;
    if (!player) {
        out = {dx * 4, dy * 4};
        return true;
    }
    sim.Kill(*player, ENEMY_ROCKET, rocket.x, rocket.y, dx, dy);
    return false;
}

void Rocket::Think(Sim& sim) {
    const double kAccelStart = 0.1 * kStep * kStep;
    const double kMaxSpeed = 12 * (2.0 / 7.0) * kStep;
    const double kAccelRate = 1.0656022367666107;          // 1.1 ^ (40/60)
    const double kTurn = 0.1 * kStep;
    prevState = state;
    if (state == Idle) {
        const int t = sim.FindTarget(pos);
        if (t >= 0) {
            mTimer = 0;
            state = Prefire;
            target = t;
        }
        return;
    }
    const Ninja& p = sim.player(target);
    if (state == Prefire) {
        if (p.dead()) {
            state = Idle;
            return;
        }
        if (!(10 * kTime <= ++mTimer)) return;
        rocket = pos;
        mAccel = kAccelStart;
        mSpeed = 0;
        const double dx = p.pos().x - pos.x, dy = p.pos().y - pos.y, d2 = dx * dx + dy * dy;
        if (d2 != 0) dir = {dx / std::sqrt(d2), dy / std::sqrt(d2)};
        else dir = {1, 0};
        sim.grid.Add(rocket, this);
        state = Homing;
        return;
    }
    if (mSpeed < kMaxSpeed) {
        mAccel *= kAccelRate;
        mSpeed += mAccel;
    } else {
        mSpeed = kMaxSpeed;
    }
    const Vec2 old = rocket, vel{mSpeed * dir.x, mSpeed * dir.y};
    rocket.x += vel.x;
    rocket.y += vel.y;
    sim.grid.Move(rocket, this);
    bool hitWall = false;
    sim.segs.ForRegion(Min(old.x, rocket.x), Min(old.y, rocket.y), Max(old.x, rocket.x), Max(old.y, rocket.y),
                       [&](const Segment& s) {
                           Vec2 h, m;
                           hitWall = s.IntersectRay(old, vel, h, m) < 2;
                           return !hitWall;
                       });
    if (hitWall) {
        Explode(sim);
        return;
    }
    if (!p.dead()) {
        double dx = p.pos().x + p.vel().x * kTime - (rocket.x + vel.x * kTime);
        double dy = p.pos().y + p.vel().y * kTime - (rocket.y + vel.y * kTime);
        const double d2 = dx * dx + dy * dy;
        if (d2 == 0) return;
        dx /= std::sqrt(d2);
        dy /= std::sqrt(d2);
        const double px = -dir.y, py = dir.x;
        const double side = px * dx + py * dy;
        dir.x += kTurn * side * px;
        dir.y += kTurn * side * py;
        const double len = dir.Len();
        if (len == 0) dir = {0, 0};
        else {
            const double inv = 1 / len;
            dir.x *= inv;
            dir.y *= inv;
        }
    }
    sim.fx().RocketSmoke(rocket, std::atan2(dir.y, dir.x));
}

}  // namespace n
