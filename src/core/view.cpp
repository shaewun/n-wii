#include "view.h"
#include <cmath>
#include <cstring>

namespace n {

namespace {
constexpr double kDeg = 180 / kPi;
enum Anim { Stand, Run, Skid, Air, WallSlide, DeadAnim, Celebrate, Off };

// Frames (0-based) on which the original's timeline scripts stop, or jump.
struct Stop { const char* symbol; int frame; };
const Stop kStops[] = {
    {"door_locked", 0}, {"door_locked", 10}, {"door_locked_switch", 0}, {"door_locked_switch", 1},
    {"door_regular", 0}, {"door_regular", 8}, {"door_regular", 17}, {"door_trap", 0}, {"door_trap", 10},
    {"door_trap_switch", 0}, {"door_trap_switch", 1}, {"drone_chaingun", 2}, {"drone_chaingun", 4},
    {"drone_laser", 0}, {"drone_laser", 13}, {"drone_zap", 0}, {"exitdoor", 16}, {"floorguard", 0},
    {"floorguard", 2}, {"gold", 0}, {"gold", 17}, {"launchpad", 0}, {"mine", 0}, {"mine", 1},
    {"rocket_base", 0}, {"rocket_base", 4}, {"turret", 0}, {"turret", 7}, {"turret", 8}, {"turret", 9}, {"turret", 16},
};
const int kNinjaStops[] = {10, 165, 232, 311, 353, 447, 505, 657, 742, 796};

// Bodies that stay where they were placed.
bool Fixed(EntityType t) {
    switch (t) {
    case EntityType::Gold: case EntityType::Mine: case EntityType::ExitDoor: case EntityType::ExitSwitch:
    case EntityType::Launchpad: case EntityType::Oneway: case EntityType::Turret: case EntityType::Rocket:
    case EntityType::Door: return true;
    default: return false;
    }
}

double Clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
}  // namespace

View::View(const Art& art) : mArt(art) {
    static const char* const kFx[kFxKinds][3] = {
        {"fx_dust0", "fx_dust1"}, {"fx_blood0", "fx_blood1"}, {"fx_chain_bullet"},
        {"fx_chain_debris0", "fx_chain_debris1", "fx_chain_debris2"}, {"fx_chain_flash0", "fx_chain_flash1"},
        {"fx_laser_charge0", "fx_laser_charge1", "fx_laser_charge2"}, {"fx_laser_spark0", "fx_laser_spark1", "fx_laser_spark2"},
        {"fx_zap0", "fx_zap1", "fx_zap2"}, {"fx_zapv0", "fx_zapv1", "fx_zapv2"}, {"fx_turret_bullet"}, {"fx_turret_debris0"},
        {"fx_fireburst0", "fx_fireburst1"}, {"fx_fireball0", "fx_fireball1", "fx_fireball2"},
        {"fx_rocket_smoke0", "fx_rocket_smoke1", "fx_rocket_smoke2"},
    };
    for (int k = 0; k < kFxKinds; k++) {
        mFxCount[k] = 0;
        for (const char* name : kFx[k]) if (name) mFxSymbols[k][mFxCount[k]++] = int16_t(art.Find(name));
    }
    for (auto& s : kStops) mStops.push_back({int16_t(art.Find(s.symbol)), int16_t(s.frame)});
    mNinja = art.Find("ninja");
    mBody = art.Find("ragdoll_body");
    mArm = art.Find("ragdoll_arm");
    mLeg = art.Find("ragdoll_leg");
    mTiles = art.Find("tiles");
    mEye = art.Find("drone_eye");
    mGunEye = art.Find("drone_chaingun_eye");
    mBlast = art.Find("laser_blast");
    mPlayerSfx = art.Find("sfx_playerMC");
    mRagSfx = art.Find("sfx_ragdollMC");
    const int loops = art.Find("sfx_playerLoopMC");
    if (loops >= 0) {
        mSkidId = art.SoundAt(loops, art.Label(loops, "skid_start"));
        mSlideId = art.SoundAt(loops, art.Label(loops, "wallslide_start"));
    }
    mBack.reserve(kMaxParticles);
    mFront.reserve(kMaxParticles);
    mSounds.reserve(64);
}

double View::Rnd() {                     // 0..1, looks only
    mSeed ^= mSeed << 13; mSeed ^= mSeed >> 17; mSeed ^= mSeed << 5;
    return (mSeed >> 8) / 16777216.0;
}

bool View::Stops(int symbol, int frame) const {
    for (auto& s : mStops)
        if (s.symbol == symbol && s.frame == frame) return true;
    return false;
}

void View::Go(Clip& c, const char* label, bool play) {
    c.frame = int16_t(mArt.Label(c.symbol, label));
    c.playing = play && !Stops(c.symbol, c.frame);
    if (play) Play(mArt.SoundAt(c.symbol, c.frame));
}

void View::Advance(Clip& c) {
    if (!c.playing) return;
    if (++c.frame >= mArt.Frames(c.symbol)) c.frame = 0;
    Play(mArt.SoundAt(c.symbol, c.frame));
    if (Stops(c.symbol, c.frame)) c.playing = false;
}

void View::Start(Sim& sim) {
    mSim = &sim;
    sim.SetFx(this);
    mActors.assign(sim.entities().size(), {});
    mBack.clear();
    mFront.clear();
    mSounds.clear();
    mSkid = mSlide = 0;
    for (auto& v : mNinjas) { v = {}; v.playing = true; v.anim = Off; }
    mStill++;
    for (size_t i = 0; i < mActors.size(); i++) {
        Entity& e = *sim.entities()[i];
        Actor& a = mActors[i];
        auto Set = [&](Clip& c, const char* symbol, const char* label = nullptr) {
            c.symbol = int16_t(mArt.Find(symbol));
            if (label && c.symbol >= 0) c.frame = int16_t(mArt.Label(c.symbol, label));
        };
        switch (e.type) {
        case EntityType::Gold: Set(a.body, "gold"); break;
        case EntityType::Mine: Set(a.body, "mine"); break;
        case EntityType::Launchpad: { auto& l = static_cast<Launchpad&>(e); Set(a.body, "launchpad"); a.orn = float(std::atan2(l.normal.y, l.normal.x)); break; }
        case EntityType::ExitDoor: Set(a.body, "exitdoor"); break;
        case EntityType::ExitSwitch: Set(a.body, "exitswitch", "closed"); break;
        case EntityType::Oneway: { auto& l = static_cast<Oneway&>(e); Set(a.body, "oneway"); a.orn = float(std::atan2(l.normal.y, l.normal.x)); break; }
        case EntityType::BounceBlock: Set(a.body, "bounceblock"); break;
        case EntityType::Door: {
            auto& d = static_cast<Door&>(e);
            a.orn = d.horizontal ? 0 : float(kPi / 2);
            if (d.kind == Door::Regular) { Set(a.body, "door_regular", "closed"); }
            else if (d.kind == Door::Locked) { Set(a.body, "door_locked", "closed"); Set(a.extra, "door_locked_switch", "closed"); }
            else { Set(a.body, "door_trap", "opened"); Set(a.extra, "door_trap_switch", "open"); }
            a.state = d.kind == Door::Trap;
            break;
        }
        case EntityType::Thwomp: {
            auto& t = static_cast<Thwomp&>(e);
            Set(a.body, "thwomp");
            a.orn = float(t.horizontal ? (t.dir < 0 ? kPi : 0) : (t.dir < 0 ? 1.5 : 0.5) * kPi);
            break;
        }
        case EntityType::FloorGuard: Set(a.body, "floorguard", "idle"); break;
        case EntityType::DroneZap: Set(a.body, "drone_zap"); break;
        case EntityType::DroneChaser: Set(a.body, "drone_chaser", "idle"); break;
        case EntityType::DroneLaser: Set(a.body, "drone_laser", "move"); a.extra.symbol = int16_t(mBlast); break;
        case EntityType::DroneChaingun: Set(a.body, "drone_chaingun", "move"); break;
        case EntityType::Turret: Set(a.body, "turret", "idle"); Set(a.extra, "turret_crosshair", "aim_off"); break;
        case EntityType::Rocket: Set(a.body, "rocket_base", "idle"); Set(a.extra, "rocket"); a.extra.playing = true; break;
        }
        a.restFrame = a.body.frame;
    }
}

void View::BeginTick() {
    mSounds.clear();
    mGoldPlayed = false;
    for (auto& a : mActors) {
        Advance(a.body);
        if (a.extra.symbol >= 0) Advance(a.extra);
        if (a.body.symbol < 0) continue;
        // Two timelines end by jumping back to their resting frame.
        const Entity& e = *mSim->entities()[size_t(&a - mActors.data())];
        if (e.type == EntityType::DroneChaingun && a.body.playing && a.body.frame == 6) Go(a.body, "move", false);
        if (e.type == EntityType::Rocket && a.body.playing && a.body.frame == 7) Go(a.body, "idle", false);
    }
    for (int i = 0; i < mSim->playerCount(); i++) {
        NinjaView& v = mNinjas[i];
        if (!v.playing || v.anim == DeadAnim || v.anim == Off) continue;
        v.frame++;
        for (int s : kNinjaStops) if (v.frame == s) v.playing = false;
    }
    for (auto* list : {&mBack, &mFront}) {
        size_t n = 0;
        for (auto& p : *list)
            if (++p.frame < mArt.Frames(p.symbol) - 1) (*list)[n++] = p;    // the last frame removes the clip
        list->resize(n);
    }
}

void View::EndTick() {
    bool changed = false;
    for (size_t i = 0; i < mActors.size(); i++) {
        Entity& e = *mSim->entities()[i];
        Actor& a = mActors[i];
        UpdateActor(e, a);
        if (!Fixed(e.type)) continue;
        const int16_t rest = a.body.playing || a.extra.playing ? int16_t(-1) : a.body.frame;
        // A rocket's `extra` is its missile, which has nothing to do with the base.
        const int16_t now = e.type == EntityType::Rocket ? (a.body.playing ? int16_t(-1) : a.body.frame) : rest;
        changed |= now != a.restFrame;
        a.restFrame = now;
    }
    if (changed) mStill++;
    mSkid = mSlide = 0;
    for (int i = 0; i < mSim->playerCount(); i++) UpdateNinja(mSim->player(i), mNinjas[i]);
}

void View::UpdateActor(Entity& e, Actor& a) {
    auto Changed = [&](int s) { const bool c = s != a.state; a.state = s; return c; };
    switch (e.type) {
    case EntityType::Gold: if (Changed(static_cast<Gold&>(e).collected)) Go(a.body, "collected", true); break;
    case EntityType::Mine: if (Changed(static_cast<Mine&>(e).exploded)) Go(a.body, "exploded", true); break;
    case EntityType::ExitDoor: if (Changed(static_cast<ExitDoor&>(e).open)) Go(a.body, "open", true); break;
    case EntityType::ExitSwitch: if (Changed(static_cast<ExitSwitch&>(e).door->open)) Go(a.body, "open", false); break;
    case EntityType::Launchpad: {
        auto& l = static_cast<Launchpad&>(e);
        if (Changed(l.fired) && a.state) Go(a.body, "launch", true);
        l.fired = false;
        break;
    }
    case EntityType::Door: {
        auto& d = static_cast<Door&>(e);
        if (!Changed(d.open)) break;
        Go(a.body, d.open ? "open" : "close", true);
        if (a.extra.symbol >= 0) Go(a.extra, d.open ? "open" : "closed", true);
        break;
    }
    case EntityType::FloorGuard:
        if (Changed(static_cast<FloorGuard&>(e).state)) Go(a.body, a.state ? "chase" : "idle", a.state != 0);
        break;
    case EntityType::DroneChaser: {
        auto& d = static_cast<ChaserDrone&>(e);
        // The original rewinds to "idle" on the very next tick, so only the
        // first chase frame ever shows. Kept.
        if (d.startedChasing) Go(a.body, "chase", true); else Go(a.body, "idle", false);
        d.startedChasing = false;
        break;
    }
    case EntityType::DroneChaingun:
        if (!Changed(static_cast<ShooterDrone&>(e).state)) break;
        if (a.state == ShooterDrone::Idle) Go(a.body, "move", false);
        else if (a.state == ShooterDrone::Prefiring) Go(a.body, "prefire", true);
        else if (a.state == ShooterDrone::Firing) Go(a.body, "fire", false);
        else Go(a.body, "postfire", true);
        break;
    case EntityType::DroneLaser: {
        auto& d = static_cast<LaserDrone&>(e);
        if (!Changed(d.state)) break;
        if (a.state == ShooterDrone::Idle) Go(a.body, "move", false);
        else if (a.state == ShooterDrone::Prefiring) { Go(a.body, "prefire", true); a.beam = d.hit; }
        else if (a.state == ShooterDrone::Firing) { Go(a.body, "firing", false); a.beam = d.hit; a.extra.frame = 0; a.extra.playing = true; }
        else { Go(a.body, "postfire", true); a.extra.playing = false; }
        break;
    }
    case EntityType::Turret: {
        auto& t = static_cast<Turret&>(e);
        enum { Idle, Pre, Firing, Post };
        int base = a.state, cross = a.state2;
        if (t.fired) { base = Firing; t.fired = false; }
        else if (t.state == Turret::Idle) { base = Idle; cross = 0; }
        else if (t.state == Turret::Prefire) { base = Pre; cross = 4; }
        else if (t.state == Turret::Postfire) { base = Post; cross = 5; }
        else if (t.state == Turret::Targetting) cross = 1 + t.region;
        static const char* const kBase[] = {"idle", "prefire", "firing", "postfire"};
        static const char* const kCross[] = {"aim_off", "aim_far", "aim_mid", "aim_near", "prefire", "postfire"};
        if (Changed(base)) Go(a.body, kBase[base], base != Idle);
        if (cross != a.state2) Go(a.extra, kCross[cross], false);
        a.state2 = cross;
        break;
    }
    case EntityType::Rocket: {
        auto& r = static_cast<Rocket&>(e);
        enum { Idle, Fire, Explode };
        int base = a.state;
        if (r.prevState == Rocket::Prefire && r.state == Rocket::Homing) base = Fire;
        else if (r.prevState == Rocket::Homing && r.state != Rocket::Homing) base = Explode;
        else if (r.state != Rocket::Homing) base = Idle;
        a.state2 = r.state == Rocket::Homing;
        if (Changed(base)) Go(a.body, base == Idle ? "idle" : base == Fire ? "fire" : "explode", base != Idle);
        break;
    }
    default: break;
    }
}

void View::UpdateNinja(Ninja& p, NinjaView& v) {
    const int old = v.anim;
    double vel = 0;
    const Vec2 &pv = p.vel(), &fn = p.floorNormal();
    switch (p.state()) {
    case Ninja::Disabled: v.anim = Off; return;
    case Ninja::Dead: v.anim = DeadAnim; return;
    case Ninja::Wallsliding:
        v.anim = WallSlide;
        v.orn = 0;
        v.facing = p.wallNormal().x > 0 ? -1 : 1;
        vel = pv.y;
        break;
    default:
        if (p.inAir()) {
            v.anim = Air;
            vel = pv.y;
            if (p.state() == Ninja::Jumping) v.orn = 0; else v.orn -= 0.1 * v.orn;
        } else {
            v.orn = std::atan2(fn.y, fn.x) + 0.5 * kPi;
            const double along = pv.x * -fn.y + pv.y * fn.x;
            if (p.state() == Ninja::Running) { v.anim = Run; vel = std::fabs(along); }
            else if (p.state() == Ninja::Skidding) { v.anim = Skid; vel = along; }
            else if (p.state() == Ninja::Standing) v.anim = Stand;
            else if (p.state() == Ninja::Celebrating) v.anim = Celebrate;
        }
        if (pv.x < -0.01) v.facing = -1; else if (pv.x > 0.01) v.facing = 1;
    }
    v.prevFrame = v.frame;
    if (v.anim != old) {
        v.playing = v.anim == Stand || v.anim == Celebrate;
        static const char* const kLabel[] = {"STAND", "RUN", "SKID", nullptr, "WALLSLIDE"};
        if (v.anim == Celebrate) {
            char label[] = "CELEBRATE_NEW1";
            label[13] = char('1' + int(Rnd() * 9));
            v.frame = mArt.Label(mNinja, label);
        } else if (v.anim != Air) {
            v.frame = mArt.Label(mNinja, kLabel[v.anim]);
        }
    }
    if (v.anim == WallSlide) mSlide = float(Max(mSlide, Min(1, std::fabs(vel * 0.7))));
    if (v.anim == Skid) mSkid = float(Max(mSkid, Min(1, std::fabs(vel))));
    if (v.anim == Air) {
        const double up = -1 * kStep, down = 2.5 * kStep;
        const double t = vel < 0 ? (vel < up ? -1 : -(vel / up)) : (vel > down ? 1 : std::sqrt(vel / down));
        v.frame = 93 + FloorInt(t * 9);          // 1-based 94 in the original
        v.playing = false;
    } else if (v.anim == Run) {
        const double steps = vel / 0.9 + v.leftover;
        const int whole = FloorInt(steps);
        v.leftover = steps - whole;
        v.frame = 12 + (v.frame - 12 + whole) % 72;
    }
}

// Bases, switches and exits lie under everything else.
void View::DrawUnder(Canvas& out, const Entity& e, const Actor& a) const {
    switch (e.type) {
    case EntityType::ExitDoor: case EntityType::ExitSwitch: case EntityType::Launchpad:
    case EntityType::Oneway: case EntityType::Turret: case EntityType::Rocket:
        DrawClip(out, a.body, Matrix::At(e.pos.x, e.pos.y, a.orn));
        break;
    case EntityType::Door:
        DrawClip(out, a.extra, Matrix::At(e.pos.x, e.pos.y));
        break;
    default: break;
    }
}

void View::DrawOver(Canvas& out, const Entity& e, const Actor& a) const {
    if (e.type == EntityType::Gold || e.type == EntityType::Mine) {
        DrawClip(out, a.body, Matrix::At(e.pos.x, e.pos.y));
    } else if (e.type == EntityType::Door) {
        const Segment& s = static_cast<const Door&>(e).seg;
        DrawClip(out, a.body, Matrix::At((s.p0.x + s.p1.x) / 2, (s.p0.y + s.p1.y) / 2, a.orn));
    }
}

void View::DrawStill(Canvas& under, Canvas& over) const {
    if (!mSim) return;
    const auto& ents = mSim->entities();
    for (size_t i = ents.size(); i-- > 0;)          // the last one lies lowest
        if (Fixed(ents[i]->type) && mActors[i].restFrame >= 0) DrawUnder(under, *ents[i], mActors[i]);
    for (size_t i = 0; i < ents.size(); i++)
        if (Fixed(ents[i]->type) && mActors[i].restFrame >= 0) DrawOver(over, *ents[i], mActors[i]);
}

void View::DrawMoving(Canvas& back, Canvas& out) const {
    if (!mSim) return;
    const auto& ents = mSim->entities();
    for (size_t i = ents.size(); i-- > 0;)
        if (Fixed(ents[i]->type) && mActors[i].restFrame < 0) DrawUnder(back, *ents[i], mActors[i]);
    for (auto& p : mBack) mArt.Draw(back, p.symbol, p.frame, p.m);
    for (size_t i = 0; i < ents.size(); i++) {
        const Entity& e = *ents[i];
        const Actor& a = mActors[i];
        if (Fixed(e.type) && a.restFrame < 0) DrawOver(out, e, a);
        if (Fixed(e.type) && e.type != EntityType::Turret && e.type != EntityType::Rocket) continue;
        const Matrix at = Matrix::At(e.pos.x, e.pos.y, a.orn);
        switch (e.type) {
        case EntityType::BounceBlock: case EntityType::Thwomp: case EntityType::FloorGuard:
            DrawClip(out, a.body, at);
            break;
        case EntityType::DroneLaser:
            if (a.state == ShooterDrone::Prefiring) out.Line(float(e.pos.x), float(e.pos.y), float(a.beam.x), float(a.beam.y), 0, 0xcb7679ff);
            if (a.state == ShooterDrone::Firing) out.Line(float(e.pos.x), float(e.pos.y), float(a.beam.x), float(a.beam.y), 3, 0x882222ff);
            // fall through
        case EntityType::DroneZap: case EntityType::DroneChaser: case EntityType::DroneChaingun: {
            DrawClip(out, a.body, at);
            const Matrix eye = Matrix::At(e.pos.x, e.pos.y, static_cast<const Drone&>(e).orn);
            mArt.Draw(out, e.type == EntityType::DroneChaingun ? mGunEye : mEye, 0, eye);
            if (e.type == EntityType::DroneLaser && a.state == ShooterDrone::Firing) {
                const double s = (30 + 200.0 * static_cast<const LaserDrone&>(e).timer / LaserDrone::kDuration) / 100;
                DrawClip(out, a.extra, Matrix::At(a.beam.x, a.beam.y, 0, s, s));
            }
            break;
        }
        case EntityType::Turret: { const Vec2& t = static_cast<const Turret&>(e).aim; DrawClip(out, a.extra, Matrix::At(t.x, t.y)); break; }
        case EntityType::Rocket:
            if (a.state2) {
                auto& r = static_cast<const Rocket&>(e);
                DrawClip(out, a.extra, Matrix::At(r.rocket.x, r.rocket.y, std::atan2(r.dir.y, r.dir.x)));
            }
            break;
        default: break;
        }
    }
    for (int i = mSim->playerCount(); i-- > 0;) {
        const Ninja& p = mSim->player(i);
        const NinjaView& v = mNinjas[i];
        constexpr double kScale = 0.2;
        if (v.anim == Off) continue;
        if (v.anim != DeadAnim) {
            mArt.Draw(out, mNinja, v.frame, Matrix::At(p.pos().x, p.pos().y, v.orn, v.facing * kScale, kScale), playerColour[i]);
            continue;
        }
        const Ragdoll& r = p.ragdoll();
        const int limbs[5] = {mBody, mArm, mArm, mLeg, mLeg};
        const int flip[5] = {-1, 1, 1, -1, -1};
        for (int s = 5; s-- > 0;) {
            const auto& st = r.sticks()[s];
            const Vec2 &p0 = r.point(st.a).pos, &p1 = r.point(st.b).pos;
            const double dx = p1.x - p0.x, dy = p1.y - p0.y;
            const double len = Clamp(std::sqrt(dx * dx + dy * dy) / st.maxLen, 0, 1);
            mArt.Draw(out, limbs[s], IMin(100, int(100 * len)), Matrix::At(p0.x, p0.y, std::atan2(dy, dx), kScale, flip[s] * v.facing * kScale), playerColour[i]);
        }
    }
    for (auto& p : mFront) mArt.Draw(out, p.symbol, p.frame, p.m);
}

void View::DrawTiles(Canvas& out) const {
    for (int row = 0; row < kRows; row++)
        for (int col = 0; col < kCols; col++)
            mArt.Draw(out, mTiles, mSim->tiles()[row * kCols + col], Matrix::At(col * 24 + 12, row * 24 + 12));
}

// ---- particles -------------------------------------------------------------

bool View::Spawn(FxKind kind, double x, double y, double degrees, double sx, double sy, bool limited, bool back) {
    auto& list = back ? mBack : mFront;
    if (list.size() >= (limited ? kSoftLimit : kMaxParticles)) return false;
    const int16_t symbol = mFxSymbols[kind][int(Rnd() * mFxCount[kind])];
    if (symbol >= 0) list.push_back({symbol, 0, Matrix::At(x, y, degrees / kDeg, sx, sy)});
    return true;
}

void View::FloorDust(const Vec2& p, double r, const Vec2& nrm, double deg, int dir, double speed) {
    if (Rnd() > 0.2) return;
    Spawn(Dust, p.x - nrm.x * r, p.y - nrm.y * r, deg - dir * 8 + (Rnd() * 10 - 5), dir * Min(64, 10 + speed * 10) / 100, 0.1, false, true);
}

void View::WallDust(const Vec2& p, double r, const Vec2& nrm, double speed) {
    if (Rnd() > 0.3) return;
    Spawn(Dust, p.x - nrm.x * r, p.y - nrm.y * r - (Rnd() * r * 2 - r), 90 - nrm.x * 8 + (Rnd() * 10 - 5), Min(64, 10 + speed * 20) / 100, 0.1, false, true);
}

void View::JumpDust(double x, double y, double deg) {
    for (int i = 0, s = 1; i <= 4; i++, s = -s) {
        const double rot = deg - s * 20 + (Rnd() * 20 - 10), sx = s * (10 + Rnd() * 8) / 100;
        Spawn(Dust, x, y, rot, sx, (10 + Rnd() * 5) / 100);
    }
}

void View::LandDust(double x, double y, double deg, double speed) {
    for (int i = 0, s = 1; i <= 4; i++, s = -s) {
        const double rot = deg - s * 40 + (Rnd() * 20 - 10);
        Spawn(Dust, x, y, rot, s * (5 + Rnd() * 5 + speed) / 100, (15 + speed * 2) / 100);
    }
}

void View::Blood(double x, double y, double vx, double vy, int count) {
    for (int i = 0; i <= count; i++) {
        const double sx = Clamp(vx * (6 + Rnd() * 3) - (Rnd() * 60 - 30), -64, 64) / 100;
        const double sy = Clamp(vy * (6 + Rnd() * 3) - (Rnd() * 60 - 30), -64, 64) / 100;
        Spawn(BloodDrop, x - (Rnd() * 8 - 4), y - (Rnd() * 8 - 4), 0, sx, sy, true);
    }
}

void View::RagBlood(double x, double y, double vx, double vy) {
    const double sx = Clamp(vx * (6 + Rnd() * 3) - (Rnd() * 40 - 20), -64, 64) / 100;
    const double sy = Clamp(vy * (6 + Rnd() * 3) - (Rnd() * 40 - 20), -64, 64) / 100;
    Spawn(BloodDrop, x - (Rnd() * 8 - 4), y - (Rnd() * 8 - 4), 0, sx, sy, true);
}

void View::RagDust(const Vec2& p, double r, double vx, double vy, double amount) {
    if (Rnd() > 0.2 || !(amount > 0)) return;
    vx /= amount;
    vy /= amount;
    Spawn(Dust, p.x - vx * r, p.y - vy * r, std::atan2(vy, vx) * kDeg + (Rnd() * 20 - 10), Min(64, 20 + 2 * amount) / 100, 0.1, false, true);
}

void View::RocketSmoke(const Vec2& p, double a) {
    if (Rnd() > 0.2) return;
    const double rot = a * kDeg + 10 * (Rnd() * 2 - 1), sx = (20 + Rnd() * 20) / 100;
    Spawn(Smoke, p.x, p.y, rot, sx, (20 + Rnd() * 20) / 100);
}

void View::Explosion(const Vec2& p) {
    const double a = Rnd(), b = Rnd(), c = Rnd(), d = Rnd(), e = Rnd();
    Spawn(FireBurst, p.x, p.y, 0, (15 + a * 15) / 100, (15 + b * 15) / 100);
    const double x1 = (20 + c * 20) / 100, x2 = (20 + d * 30) / 100, y1 = (20 + e * 20) / 100, y2 = (20 + a * 10) / 100;
    Spawn(FireBall, p.x, p.y, 360 * a, x1, y1);
    Spawn(FireBall, p.x, p.y, 360 * b, x1, y2);
    Spawn(FireBall, p.x, p.y, 360 * e, x2, y2);
    Spawn(FireBall, p.x, p.y, 360 * c, x2, y1);
}

void View::TurretBullet(const Vec2& from, const Vec2& to) {
    Spawn(TurretShot, from.x, from.y, 0, (to.x - from.x) / 100, (to.y - from.y) / 100);
    const double u = (40 + Rnd() * 20) / 100, v = (20 + Rnd() * 40) / 100;
    const double rot = std::atan2(from.y - to.y, from.x - to.x) * kDeg;
    Spawn(TurretDebris, to.x, to.y, rot + (5 + Rnd() * 15), u, v);
    Spawn(TurretDebris, to.x, to.y, rot - (5 + Rnd() * 15), v, u);
}

void View::LaserCharge(const Vec2& p) {
    if (Rnd() > 0.9) return;
    const double sx = (20 + Rnd() * 20) / 100, sy = (10 + Rnd() * 20) / 100;
    Spawn(LaserChargeFx, p.x, p.y, Rnd() * 360, sx, sy);
}

void View::Zap(double x, double y, double a) {
    for (int i = 0; i <= 4; i++) {
        const double sx = (30 + Rnd() * 30) / 100, sy = (30 + Rnd() * 20) / 100;
        Spawn(ZapFx, x, y, a * kDeg + 20 * (Rnd() * 2 - 1), sx, sy, true);
    }
}

void View::ZapThwomp(const Vec2& p, double x, double y, bool horizontal) {
    for (int i = 0; i <= 4; i++) {
        if (horizontal) Spawn(ZapFx, p.x + x, p.y - y + y * Rnd(), 0, (4 * x + 20 * (Rnd() * 2 - 1)) / 100, (60 + 60 * Rnd()) / 100, true);
        else Spawn(ZapV, p.x - x + x * Rnd(), p.y + y, 0, (60 + 60 * Rnd()) / 100, (4 * y + 20 * (Rnd() * 2 - 1)) / 100, true);
    }
}

void View::ChainBullet(const Vec2& from, const Vec2& to) {
    const double a = Rnd() * 2 - 1, b = Rnd() * 2 - 1, c = Rnd() * 2 - 1;
    const double dx = to.x - from.x, dy = to.y - from.y, rot = std::atan2(dy, dx) * kDeg;
    Spawn(ChainFlash, from.x, from.y, rot, (30 + a * 10) / 100, (20 + b * 20) / 100);
    Spawn(Bullet, from.x, from.y, rot, std::sqrt(dx * dx + dy * dy) / 100, 1);
    Spawn(ChainDebris, to.x, to.y, rot - 180 + 15 * a, (30 + 15 * b) / 100, 1);
    Spawn(ChainDebris, to.x, to.y, rot - 180 + 15 * b, (30 + 15 * c) / 100, 1);
}

// ---- sounds and pose -------------------------------------------------------

void View::Sound(Sfx s) {
    static const char* const kPlayer[] = {"jump", "land", "", "explode1", "explode2", "fall", "laser", "zap1", "zap2", "shot1", "shot2"};
    static const char* const kRag[] = {"hard1", "hard2", "hard3", "med1", "med2", "soft1", "soft2"};
    if (s == Sfx::Gold) {                // at most once per tick
        if (!mGoldPlayed) Play(-1);
        mGoldPlayed = true;
        return;
    }
    const bool rag = s >= Sfx::RagHard1;
    const int mc = rag ? mRagSfx : mPlayerSfx;
    if (mc < 0) return;
    const char* label = rag ? kRag[int(s) - int(Sfx::RagHard1)] : kPlayer[int(s)];
    for (int f = mArt.Label(mc, label), end = f + 2; f < end; f++)
        if (const int id = mArt.SoundAt(mc, f)) { Play(id); break; }
}

bool View::NinjaPose(int player, Vec2 pos[6], Vec2 vel[6]) {
    const NinjaView& v = mNinjas[player];
    const float *now = mArt.Pose(v.frame), *old = mArt.Pose(v.prevFrame);
    if (!now || !old) return false;
    for (int i = 0; i < 6; i++) {
        pos[i] = {now[i * 2] * 0.2, now[i * 2 + 1] * 0.2};
        vel[i] = {(now[i * 2] - old[i * 2]) * 0.2, (now[i * 2 + 1] - old[i * 2 + 1]) * 0.2};
    }
    return true;
}

}  // namespace n
