#include "game.h"
#include <cstdio>
#include <cstring>

namespace n {

namespace {
constexpr uint32_t kDark = 0x2a2a30ff, kLight = 0xf4f4f8ff, kPanel = 0x797988ff, kSoft = 0xa8a8b4ff, kHi = 0xc8202aff;
uint32_t U32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
}

void SaveData::Write(uint8_t o[kBytes]) const {
    memset(o, 0, kBytes);
    memcpy(o, "NWS1", 4);
    memcpy(o + 4, beaten, sizeof beaten);
    o[19] = uint8_t(episode < 0 ? 255 : episode);
    o[20] = uint8_t(level);
    o[21] = coop;
    for (int i = 0; i < 4; i++) o[22 + i] = uint8_t(uint32_t(ticks) >> (24 - 8 * i));
    uint8_t sum = 0;
    for (int i = 0; i < kBytes - 1; i++) sum = uint8_t(sum * 31 + o[i]);
    o[kBytes - 1] = sum;
}

bool SaveData::Read(const uint8_t* in, size_t size) {
    if (size < size_t(kBytes) || memcmp(in, "NWS1", 4)) return false;
    uint8_t sum = 0;
    for (int i = 0; i < kBytes - 1; i++) sum = uint8_t(sum * 31 + in[i]);
    if (sum != in[kBytes - 1]) return false;
    memcpy(beaten, in + 4, sizeof beaten);
    episode = in[19] < kEpisodes ? in[19] : int16_t(-1);
    level = in[20] < 5 ? in[20] : int16_t(0);
    coop = in[21] != 0;
    ticks = int32_t(U32(in + 22));
    if (ticks <= 0) episode = -1;
    return true;
}

bool Game::Load(const uint8_t* lv, size_t ln, const uint8_t* rp, size_t rn) {
    mLevels.clear();
    mDemos.clear();
    for (size_t o = 0; o + 12 <= ln;) {
        const size_t len = U32(lv + o + 8);
        if (len > ln - o - 12) return false;
        mLevels.push_back({lv + o + 12, len});
        o += 12 + len;
    }
    for (size_t o = 0; o + 8 <= rn;) {
        const size_t id = U32(rp + o), len = U32(rp + o + 4);
        if (len > rn - o - 8 || id >= mLevels.size()) return false;
        mDemos.push_back({int(id), {rp + o + 8, len}});
        o += 8 + len;
    }
    if (mLevels.size() != size_t(SaveData::kEpisodes) * 5 || mDemos.empty()) return false;
    NextDemo();
    return true;
}

bool Game::Begin(int level, int players) {
    const Span& s = mLevels[size_t(level)];
    if (!mSim.Load(s.data, s.size, players)) return false;
    mView.Start(mSim);
    mWalls++;
    mGold = 0;
    return true;
}

void Game::NextDemo() {
    mDemo = (mDemo + 17) % mDemos.size();        // 79 is prime: visits all
    mDemoTick = 0;
    mCooldown = kPostDelay * 3;
    Begin(mDemos[mDemo].level, 1);
}

void Game::StartEpisode(int e, int level, int ticks) {
    mEpisode = e;
    mLevel = level;
    mStart = mTicks = ticks;
    Begin(e * 5 + level, save.coop ? 2 : 1);
    mMode = Mode::Ready;
    SaveProgress();
}

void Game::SaveProgress() {
    save.episode = int16_t(mEpisode);
    save.level = int16_t(mLevel);
    save.ticks = mStart;
    saveDirty = true;
}

void Game::ToEpisodes() {
    mCursor = mEpisode;
    mMode = Mode::Episodes;
}

void Game::Won() {
    mTicks += mGold * kTicksPerGold;
    mGold = 0;
    mStart = mTicks;
    if (++mLevel < 5) {
        Begin(mEpisode * 5 + mLevel, save.coop ? 2 : 1);
        mMode = Mode::Ready;
        SaveProgress();
        return;
    }
    save.beaten[mEpisode / 8] |= uint8_t(1 << (mEpisode % 8));
    save.episode = -1;
    saveDirty = true;
    mMode = Mode::EpisodeWon;
}

void Game::Step(const Buttons* in) {
    mView.BeginTick();
    mSim.Tick(in);
    if (!mSim.done() && mMode != Mode::Title) {
        if (--mTicks <= 0) {
            mTicks = 0;
            mSim.TimeUp();
        } else {
            for (int i = 0; i < mSim.playerCount(); i++) mGold += mSim.goldThisTick(i);
        }
    }
    mView.EndTick();
}

void Game::Tick(const Pad pads[2]) {
    mClock++;
    Pad hit;                                     // newly pressed, by anyone
    bool suicide[2];
    for (int i = 0; i < 2; i++) {
        const Pad &p = pads[i], &q = mPrev[i];
        hit.left |= p.left && !q.left;
        hit.right |= p.right && !q.right;
        hit.up |= p.up && !q.up;
        hit.down |= p.down && !q.down;
        hit.jump |= p.jump && !q.jump;
        hit.back |= p.back && !q.back;
        hit.pause |= p.pause && !q.pause;
        hit.home |= p.home && !q.home;
        hit.suicide |= p.suicide && !q.suicide;
        suicide[i] = p.suicide && !q.suicide;
        mPrev[i] = p;
    }
    if (hit.home) {
        if (mMode == Mode::Title) quit = true; else hit.pause = true;
    }
    if (hit.suicide && mMode == Mode::Title) showTiming = !showTiming;
    Buttons in[2];
    for (int i = 0; i < 2; i++) in[i] = {pads[i].jump, pads[i].left, pads[i].right};
    if (!save.coop) {                            // one player: any controller works
        in[0].jump |= in[1].jump;
        in[0].left |= in[1].left;
        in[0].right |= in[1].right;
        suicide[0] |= suicide[1];
    }

    switch (mMode) {
    case Mode::Title: {
        const Demo& d = mDemos[mDemo];
        const uint8_t b = mDemoTick < d.input.size ? d.input.data[mDemoTick] : 0;
        mDemoTick++;
        const Buttons demo{(b & 1) != 0, (b & 2) != 0, (b & 4) != 0};
        Step(&demo);
        if ((mSim.done() || mDemoTick > d.input.size) && --mCooldown <= 0) NextDemo();
        const int items = save.episode >= 0 ? 3 : 2;
        if (hit.up) mTitleItem = (mTitleItem + items - 1) % items;
        if (hit.down) mTitleItem = (mTitleItem + 1) % items;
        if (hit.jump || hit.pause) {
            const int item = mTitleItem + (items == 2);      // 0 continue, 1 episodes, 2 players
            if (item == 0) StartEpisode(save.episode, save.level, save.ticks);
            else if (item == 1) { mMode = Mode::Episodes; mCursor = save.episode >= 0 ? save.episode : mCursor; }
            else { save.coop = !save.coop; saveDirty = true; }
        }
        break;
    }
    case Mode::Episodes: {
        // Twelve columns of ten, as in the original.
        if (hit.left) mCursor = (mCursor + 110) % 120;
        if (hit.right) mCursor = (mCursor + 10) % 120;
        if (hit.up) mCursor += mCursor % 10 ? -1 : 9;
        if (hit.down) mCursor += mCursor % 10 < 9 ? 1 : -9;
        if ((hit.jump || hit.pause) && save.Unlocked(mCursor)) StartEpisode(mCursor, 0, kStartTicks);
        else if (hit.back) { mMode = Mode::Title; mTitleItem = 0; NextDemo(); }
        break;
    }
    case Mode::Ready:
        if (hit.jump) mMode = Mode::Playing;
        else if (hit.back || hit.pause) ToEpisodes();
        break;
    case Mode::Playing:
        for (int i = 0; i < mSim.playerCount(); i++)
            if (suicide[i] && !mSim.player(i).dead()) mSim.Suicide(i);
        if (hit.back || hit.pause) { mMode = Mode::Paused; break; }
        Step(in);
        if (mSim.done()) {
            mMode = Mode::After;
            mCooldown = kPostDelay;
            mGoldWait = 0;
        }
        break;
    case Mode::After:
        Step(in);
        if (mCooldown > 0 && --mCooldown > 0) break;
        if (hit.jump) {
            if (mSim.won()) Won();
            else if (mTicks <= 0) { mMode = Mode::TimeUp; save.episode = -1; saveDirty = true; }
            else { Begin(mEpisode * 5 + mLevel, save.coop ? 2 : 1); mMode = Mode::Ready; }
            break;
        }
        if (hit.back || hit.pause) {
            if (mSim.won()) Won();               // keep the win before leaving
            ToEpisodes();
            break;
        }
        if (mGold > 0 && mSim.won() && --mGoldWait <= 0) {
            mGold--;
            mTicks += kTicksPerGold;
            mGoldWait = kGoldDelay;
        }
        break;
    case Mode::Paused:
        if (hit.back) ToEpisodes();
        else if (hit.jump || hit.pause || hit.left || hit.right) mMode = Mode::Playing;
        break;
    case Mode::TimeUp:
        if (hit.jump || hit.back || hit.pause) ToEpisodes();
        break;
    case Mode::EpisodeWon:
        if (hit.jump || hit.back || hit.pause) { mEpisode = (mEpisode + (mEpisode % 10 < 9)); ToEpisodes(); }
        break;
    }
}

void Game::Centre(Canvas& c, const char* t, float y, float size, uint32_t rgba) const {
    mArt.Text(c, t, (View::kWidth - mArt.TextWidth(t, size)) / 2, y, size, rgba);
}

void Game::DrawInterface(Canvas& ui) const {
    constexpr float W = View::kWidth, H = View::kHeight;
    char s[64];
    auto Box = [&](float y, float h) { ui.Rect(196, y, 400, h, 0x202028d8); };

    if (mMode == Mode::Title) {
        Box(170, 240);
        Centre(ui, "N", 250, 96, kLight);
        Centre(ui, "a wii port of metanet's n v2.0", 280, 16, kSoft);
        const char* items[3];
        int count = 0;
        if (save.episode >= 0) items[count++] = "continue";
        items[count++] = "episodes";
        items[count++] = save.coop ? "players: 2" : "players: 1";
        for (int i = 0; i < count; i++) Centre(ui, items[i], 325 + float(i) * 32, 24, i == mTitleItem ? kHi : kLight);
        return;
    }
    if (mMode == Mode::Episodes) {
        ui.Rect(0, 0, W, H, kPanel);
        Centre(ui, "episodes", 62, 32, kLight);
        for (int e = 0; e < 120; e++) {
            const float x = 48 + float(e / 10) * 58, y = 88 + float(e % 10) * 44;
            const bool open = save.Unlocked(e);
            if (e == mCursor) ui.Rect(x - 4, y - 4, 58, 44, kHi);
            ui.Rect(x, y, 50, 36, save.Beaten(e) ? 0xe0b010ff : open ? View::kBackground : 0x696976ff);
            snprintf(s, sizeof s, "%02d", e);
            mArt.Text(ui, s, x + 25 - mArt.TextWidth(s, 24) / 2, y + 26, 24, open ? kDark : kPanel);
        }
        const uint8_t* rec = mLevels[size_t(mCursor * 5)].data;
        snprintf(s, sizeof s, "%.*s", IMin(50, rec[0] << 8 | rec[1]), reinterpret_cast<const char*>(rec + 2));
        if (save.Unlocked(mCursor)) Centre(ui, s, 560, 16, kLight);
        return;
    }

    // Time bar: full at 360 seconds.
    const int bar = mArt.Find("timebar");
    if (bar >= 0) {
        const double full = double(mTicks) / (360 * 60);
        mArt.Draw(ui, bar, IMin(mArt.Frames(bar) - 1, int((full > 1 ? 1 : full) * mArt.Frames(bar) + 0.5)), Matrix());
    }
    snprintf(s, sizeof s, "%d.%03d", mTicks / 60, mTicks % 60 * 1000 / 60);
    mArt.Text(ui, s, 24, 18, 16, kLight);
    snprintf(s, sizeof s, "gold %d", mGold);
    mArt.Text(ui, s, W - 24 - mArt.TextWidth(s, 16), 18, 16, kLight);
    mArt.Text(ui, mSim.name(), 24, H - 7, 16, kLight);

    switch (mMode) {
    case Mode::Ready:
        Box(80, 60);
        Centre(ui, "press jump to begin", 118, 24, kLight);
        break;
    case Mode::After:
        if (mCooldown > 0) break;
        Box(80, 60);
        Centre(ui, mSim.won() ? "level complete!" : mTicks <= 0 ? "out of time" : "you are dead", 104, 24, kLight);
        Centre(ui, mSim.won() ? "press jump for the next level" : "press jump to retry", 128, 16, kSoft);
        break;
    case Mode::Paused:
        Box(80, 60);
        Centre(ui, "paused", 104, 24, kLight);
        Centre(ui, "jump: resume   back: quit", 128, 16, kSoft);
        break;
    case Mode::TimeUp:
        Box(240, 80);
        Centre(ui, "game over", 275, 32, kLight);
        Centre(ui, "you ran out of time", 304, 16, kSoft);
        break;
    case Mode::EpisodeWon:
        Box(240, 80);
        Centre(ui, "episode complete!", 275, 32, kLight);
        snprintf(s, sizeof s, "time left: %d.%03d", mTicks / 60, mTicks % 60 * 1000 / 60);
        Centre(ui, s, 304, 16, kSoft);
        break;
    default: break;
    }
}

}  // namespace n
