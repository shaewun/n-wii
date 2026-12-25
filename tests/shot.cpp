// Plays a level on a PC and saves a picture.
//   shot <data dir> <level 0-599> <tick> <out.ppm> [replay|idle] [scale]
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "../src/core/view.h"
#include "raster.h"
using namespace n;
static std::vector<uint8_t> Read(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
static uint32_t U32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
int main(int argc, char** argv) {
    if (argc < 5) return printf("usage: shot datadir level tick out.ppm [replay|idle] [scale]\n"), 2;
    const std::string dir = argv[1];
    const auto art = Read(dir + "/art.bin"), lv = Read(dir + "/levels.bin"), rp = Read(dir + "/replays.bin");
    const int want = atoi(argv[2]), ticks = atoi(argv[3]);
    const float scale = argc > 6 ? float(atof(argv[6])) : 1;
    static Art a;
    if (!a.Load(art.data(), art.size())) return printf("bad art.bin\n"), 1;
    size_t o = 0;
    for (int i = 0; i < want; i++) o += 12 + U32(&lv[o + 8]);
    static Sim sim;
    static View view(a);
    if (!sim.Load(&lv[o + 12], U32(&lv[o + 8]))) return printf("bad level\n"), 1;
    view.Start(sim);
    const uint8_t* rec = nullptr;
    size_t len = 0;
    if (argc > 5 && !strcmp(argv[5], "replay"))
        for (size_t r = 0; r + 8 < rp.size(); r += 8 + U32(&rp[r + 4]))
            if (int(U32(&rp[r])) == want) { rec = &rp[r + 8]; len = U32(&rp[r + 4]); }
    size_t most = 0, sounds = 0, total = 0, rebuilds = 0;
    uint32_t version = 0;
    View::Layers l;
    for (int t = 0; t < ticks; t++) {
        const uint8_t b = size_t(t) < len ? rec[t] : 0;
        Buttons in{(b & 1) != 0, (b & 2) != 0, (b & 4) != 0};
        view.BeginTick();
        sim.Tick(&in);
        view.EndTick();
        sounds += view.sounds().size();
        l.back.Clear();
        l.front.Clear();
        view.DrawMoving(l.back, l.front);
        if (version != view.stillVersion()) {
            version = view.stillVersion();
            rebuilds++;
            l.under.Clear();
            l.over.Clear();
            view.DrawStill(l.under, l.over);
        }
        const size_t n = (l.back.verts.size() + l.front.verts.size()) / 3;
        most = std::max(most, n);
        total += n;
    }
    view.DrawTiles(l.walls);
    Raster r(int(View::kWidth * scale), int(View::kHeight * scale), View::kBackground);
    for (auto* c : {&l.under, &l.back, &l.over, &l.front, &l.walls}) r.Draw(*c, scale);
    printf("%s: triangles: %zu walls, %zu still (rebuilt %zu times), moving %zu average, %zu at most; %zu sounds, %s\n", sim.name(), l.walls.verts.size() / 3,
           (l.under.verts.size() + l.over.verts.size()) / 3, rebuilds, ticks ? total / size_t(ticks) : 0, most, sounds, sim.won() ? "won" : sim.done() ? "dead" : "alive");
    return r.Save(argv[4]) ? 0 : 1;
}
