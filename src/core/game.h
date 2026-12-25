// Everything around a level: title with demo recordings, episode select, the
// timer and gold rules, pause, game over, and what gets saved. Portable.
#pragma once
#include "view.h"

namespace n {

struct Pad {                     // one player's controls, all devices merged
    bool left = false, right = false, up = false, down = false;
    bool jump = false;           // also "yes" in menus
    bool back = false;           // "no"; pauses during play
    bool pause = false;
    bool suicide = false;
    bool home = false;           // leaves the game from the title, else pauses
};

struct SaveData {
    static constexpr int kEpisodes = 120, kBytes = 32;
    uint8_t beaten[kEpisodes / 8] = {};
    int16_t episode = -1, level = 0;     // episode in progress, -1 if none
    int32_t ticks = 0;                   // time left when that level began
    bool coop = false;
    void Write(uint8_t out[kBytes]) const;
    bool Read(const uint8_t* in, size_t size);
    bool Beaten(int e) const { return beaten[e / 8] >> (e % 8) & 1; }
    bool Unlocked(int e) const { return e % 10 == 0 || Beaten(e - 1) || Beaten(e); }
};

class Game {
public:
    explicit Game(const Art& art) : mArt(art), mView(art) {}
    // The three buffers must outlive the game.
    bool Load(const uint8_t* levels, size_t levelsSize, const uint8_t* replays, size_t replaysSize);
    void Tick(const Pad pads[2]);
    // The level itself is drawn from view(); this goes on top.
    void DrawInterface(Canvas&) const;
    bool showLevel() const { return mMode != Mode::Episodes; }
    uint32_t wallsVersion() const { return mWalls; }     // changes when walls must be rebuilt
    const View& view() const { return mView; }
    bool silent() const { return mMode == Mode::Title || mMode == Mode::Paused; }

    SaveData save;
    bool quit = false;                   // set when the player leaves from the title
    bool showTiming = false;             // toggled on the title with the suicide button
    bool saveDirty = false;              // set when `save` should be stored

    enum class Mode : uint8_t { Title, Episodes, Ready, Playing, After, Paused, TimeUp, EpisodeWon };
    Mode mode() const { return mMode; }
    int ticksLeft() const { return mTicks; }
    int gold() const { return mGold; }
    int episode() const { return mEpisode; }
    int level() const { return mLevel; }

private:
    static constexpr int kStartTicks = 90 * 60, kTicksPerGold = 2 * 60, kPostDelay = 30, kGoldDelay = 8;
    struct Span { const uint8_t* data; size_t size; };
    bool Begin(int level, int players);
    void StartEpisode(int episode, int level, int ticks);
    void NextDemo();
    void Step(const Buttons* in);
    void Won();
    void SaveProgress();
    void ToEpisodes();
    void Centre(Canvas&, const char* text, float y, float size, uint32_t rgba) const;

    const Art& mArt;
    View mView;
    Sim mSim;
    std::vector<Span> mLevels;
    struct Demo { int level; Span input; };
    std::vector<Demo> mDemos;
    size_t mDemo = 0, mDemoTick = 0;
    Mode mMode = Mode::Title;
    int mCursor = 0, mTitleItem = 0;
    int mEpisode = 0, mLevel = 0, mStart = kStartTicks, mTicks = kStartTicks, mGold = 0, mGoldWait = 0, mCooldown = 0;
    uint32_t mWalls = 0, mClock = 0;
    Pad mPrev[2];
};

}  // namespace n
