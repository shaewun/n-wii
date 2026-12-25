// Menu flow, timer, gold, saves. Also draws screens when given an output folder.
//   game_test <data dir> [picture folder]
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "../src/core/game.h"
#include "raster.h"
using namespace n;
static int fails = 0, checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static std::vector<uint8_t> Read(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string dir = argv[1];
    const auto ab = Read(dir + "/art.bin"), lv = Read(dir + "/levels.bin"), rp = Read(dir + "/replays.bin");
    static Art art;
    CHECK(art.Load(ab.data(), ab.size()));
    for (size_t cut : {size_t(0), size_t(3), size_t(1000), ab.size() / 2, ab.size() - 1}) { Art bad; CHECK(!bad.Load(ab.data(), cut)); }
    static Game g(art);
    CHECK(g.Load(lv.data(), lv.size(), rp.data(), rp.size()));
    auto Shot = [&](const char* name) {
        if (argc < 3) return;
        Canvas u;
        g.DrawInterface(u);
        Raster r(int(View::kWidth), int(View::kHeight), View::kBackground);
        if (g.showLevel()) r.Draw(g.view(), 1);
        r.Draw(u, 1);
        r.Save((std::string(argv[2]) + "/" + name + ".ppm").c_str());
    };
    const Pad none[2] = {};
    auto Press = [&](void (*set)(Pad&), int who = 0) { Pad p[2]; set(p[who]); g.Tick(p); g.Tick(none); };
    auto Jump = [](Pad& p) { p.jump = true; };
    auto Back = [](Pad& p) { p.back = true; };
    auto Down = [](Pad& p) { p.down = true; };
    auto Right = [](Pad& p) { p.right = true; };
    auto Die = [](Pad& p) { p.suicide = true; };
    using M = Game::Mode;
    for (int i = 0; i < 20000; i++) g.Tick(none);        // demos keep cycling
    CHECK(g.mode() == M::Title);
    Shot("title");
    Press(Jump);
    CHECK(g.mode() == M::Episodes);
    Press(Down);
    Press(Jump);
    CHECK(g.mode() == M::Episodes);                      // 01 is still locked
    Press([](Pad& p) { p.up = true; });
    Press(Right);
    Shot("episodes");
    Press(Jump, 1);                                      // any controller
    CHECK(g.mode() == M::Ready && g.episode() == 10 && g.ticksLeft() == 5400);
    CHECK(g.saveDirty && g.save.episode == 10);
    Shot("ready");
    for (int i = 0; i < 100; i++) g.Tick(none);
    CHECK(g.ticksLeft() == 5400);                        // clock waits for you
    Press(Jump);
    CHECK(g.mode() == M::Playing);
    const int t = g.ticksLeft();
    for (int i = 0; i < 60; i++) g.Tick(none);
    CHECK(g.ticksLeft() == t - 60);
    Press(Back);
    CHECK(g.mode() == M::Paused);
    for (int i = 0; i < 60; i++) g.Tick(none);
    CHECK(g.ticksLeft() == t - 60);
    Press(Jump);
    Press(Die);
    for (int i = 0; i < 60; i++) g.Tick(none);
    CHECK(g.mode() == M::After);
    Shot("dead");
    const int left = g.ticksLeft();
    CHECK(left < 5400);
    Press(Jump);
    CHECK(g.mode() == M::Ready && g.ticksLeft() == left);     // dying keeps the clock
    Press(Jump);
    for (int i = 0; i < 5500 && g.mode() == M::Playing; i++) g.Tick(none);
    CHECK(g.mode() == M::After && g.ticksLeft() == 0);
    for (int i = 0; i < 60; i++) g.Tick(none);
    Press(Jump);
    CHECK(g.mode() == M::TimeUp && g.save.episode == -1);
    Shot("timeup");
    Press(Jump);
    CHECK(g.mode() == M::Episodes);

    SaveData a, b;
    a.beaten[3] = 0x81; a.episode = 0; a.level = 4; a.ticks = 123456; a.coop = true;
    uint8_t raw[SaveData::kBytes];
    a.Write(raw);
    CHECK(b.Read(raw, sizeof raw) && b.beaten[3] == 0x81 && b.episode == 0 && b.level == 4 && b.ticks == 123456 && b.coop);
    CHECK(b.Beaten(24) && b.Unlocked(25) && b.Unlocked(30) && !b.Unlocked(26));
    raw[7] ^= 1;
    SaveData c;
    CHECK(!c.Read(raw, sizeof raw) && c.episode == -1);
    printf("game_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
