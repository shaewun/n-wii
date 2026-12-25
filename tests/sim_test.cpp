// Checks the port against the original N v2.0 simulation, bit for bit.
//
//   sim_test <levels.bin> <replays.bin> <golden file>      check
//   sim_test <levels.bin> <replays.bin> --write            print hashes
//
// Two kinds of run, each reduced to one hash over the full state of every tick:
//   D id        Metanet's attract-mode recordings (all of them end in deaths),
//               up to the tick the player dies
//   F level s p scripted random input on every built-in level with an
//               invincible player (p = number of players)
// The golden hashes come from Metanet's own ActionScript run outside Flash.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "../src/core/sim.h"

using namespace n;
using Bytes = std::vector<uint8_t>;
static Bytes Read(const char* path) {
    std::ifstream f(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(f), {});
}
static uint32_t U32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

struct Hash {
    uint32_t h = 2166136261u;
    void Word(uint32_t w) { h = (h ^ w) * 16777619u; h ^= h >> 13; }
    void Num(double d) {
        d += 0.0;                 // -0 and 0 are the same position
        uint64_t b;
        memcpy(&b, &d, 8);
        Word(uint32_t(b));
        Word(uint32_t(b >> 32));
    }
    void Vec(const Vec2& v) { Num(v.x); Num(v.y); }
};

static void HashSim(Hash& h, Sim& s) {
    for (int i = 0; i < s.playerCount(); i++) {
        Ninja& p = s.player(i);
        h.Vec(p.pos());
        h.Vec(p.vel());
        h.Word(p.state());
        h.Word(uint32_t(s.goldThisTick(i)));
    }
    h.Word(s.won());
    for (auto& e : s.entities()) {
        h.Vec(e->pos);
        switch (e->type) {
        case EntityType::Gold: h.Word(static_cast<Gold&>(*e).collected); break;
        case EntityType::Mine: h.Word(static_cast<Mine&>(*e).exploded); break;
        case EntityType::ExitDoor: h.Word(static_cast<ExitDoor&>(*e).open); break;
        case EntityType::Door: h.Word(static_cast<Door&>(*e).open); break;
        case EntityType::Thwomp: h.Word(uint32_t(static_cast<Thwomp&>(*e).state)); break;
        case EntityType::FloorGuard: h.Word(uint32_t(static_cast<FloorGuard&>(*e).state)); break;
        case EntityType::DroneZap:
        case EntityType::DroneChaser: h.Word(uint32_t(static_cast<Drone&>(*e).facing)); break;
        case EntityType::DroneLaser: h.Vec(static_cast<LaserDrone&>(*e).hit);   // fall through
        case EntityType::DroneChaingun: h.Word(static_cast<ShooterDrone&>(*e).state); break;
        case EntityType::Turret: h.Vec(static_cast<Turret&>(*e).aim); h.Word(static_cast<Turret&>(*e).state); break;
        case EntityType::Rocket: h.Vec(static_cast<Rocket&>(*e).rocket); h.Vec(static_cast<Rocket&>(*e).dir); h.Word(static_cast<Rocket&>(*e).state); break;
        default: break;
        }
    }
}

// Buttons held for random stretches; same generator in the reference run.
struct Script {
    uint32_t s, b = 0;
    int left = 0;
    explicit Script(uint32_t seed) : s(seed) {}
    uint32_t Next() { s = s * 1664525u + 1013904223u; return s >> 16; }
    Buttons Tick() {
        if (left-- <= 0) { b = Next() & 7; left = int(Next() % 40); }
        return {(b & 1) != 0, (b & 2) != 0, (b & 4) != 0};
    }
};

int main(int argc, char** argv) {
    if (argc < 4) return printf("usage: sim_test levels.bin replays.bin golden|--write\n"), 2;
    Bytes lv = Read(argv[1]), rp = Read(argv[2]);
    std::vector<std::pair<const uint8_t*, size_t>> levels;
    for (size_t o = 0; o + 12 <= lv.size();) {
        size_t len = U32(&lv[o + 8]);
        levels.push_back({&lv[o + 12], len});
        o += 12 + len;
    }
    std::vector<std::string> lines;
    char buf[96];
    static Sim sim;
    long ticks = 0;
    for (size_t o = 0; o + 8 <= rp.size();) {
        uint32_t id = U32(&rp[o]), len = U32(&rp[o + 4]), f = 0;
        o += 8;
        if (!sim.Load(levels[id].first, levels[id].second)) return printf("level %u failed to load\n", id), 1;
        sim.invincible = false;
        Hash h;
        for (; f < len && !sim.done(); f++, ticks++) {
            const uint8_t b = rp[o + f];
            Buttons in{(b & 1) != 0, (b & 2) != 0, (b & 4) != 0};
            sim.Tick(&in);
            if (!sim.done()) HashSim(h, sim);
        }
        snprintf(buf, sizeof buf, "D %u %u %d %08x", id, f, int(sim.player(0).state()), h.h);
        lines.push_back(buf);
        o += len;
    }
    sim.invincible = true;
    for (size_t l = 0; l < levels.size(); l++)
        for (int run = 0; run < 2; run++) {
            const int players = run == 1 ? 2 : 1;
            if (!sim.Load(levels[l].first, levels[l].second, players)) return printf("level %zu failed to load\n", l), 1;
            Script a(uint32_t(l * 7919 + run * 104729 + 1)), b(uint32_t(l * 6101 + 77));
            Hash h;
            for (int f = 0; f < 900; f++, ticks++) {
                Buttons in[2];
                in[0] = a.Tick();
                in[1] = b.Tick();
                sim.Tick(in);
                HashSim(h, sim);
            }
            snprintf(buf, sizeof buf, "F %zu %d %d %08x", l, run, players, h.h);
            lines.push_back(buf);
        }
    if (!strcmp(argv[3], "--write")) {
        for (auto& s : lines) puts(s.c_str());
        return 0;
    }
    std::ifstream g(argv[3]);
    std::string s;
    size_t i = 0, bad = 0;
    while (std::getline(g, s)) {
        if (i >= lines.size() || lines[i] != s) {
            if (bad++ < 10) printf("MISMATCH original [%s] port [%s]\n", s.c_str(), i < lines.size() ? lines[i].c_str() : "-");
        }
        i++;
    }
    if (i != lines.size() || !i) bad++;
    printf("%zu runs, %ld ticks, %zu mismatches\n", lines.size(), ticks, bad);
    return bad != 0;
}
