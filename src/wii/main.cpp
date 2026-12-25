// N for Wii on the Octave engine: one widget that runs the game once per video
// frame and draws it as plain coloured triangles.
#include <gccore.h>
#include <malloc.h>
#include <ogc/lwp_watchdog.h>
#include <stdio.h>
#include <sys/stat.h>

#undef min
#undef max
#include "Engine.h"
#include "Log.h"
#include "Nodes/Widgets/Widget.h"
#include "Renderer.h"
#include "World.h"

#include "controls.h"
#include "sound.h"

extern bool gGameReadsGcPads;                // added by tools/octave.patch
extern "C" const uint8_t data_art[], data_art_end[], data_levels[], data_levels_end[], data_replays[], data_replays_end[];

namespace {

constexpr float kSafe = 0.94f;              // share of the screen the level fills, for TV overscan
const char kSaveDir[] = "sd:/apps/n-wii", kSavePath[] = "sd:/apps/n-wii/save.bin", kSaveNew[] = "sd:/apps/n-wii/save.new";

n::Art sArt;
n::Game* sGame = nullptr;

// Triangles stored once in the GPU's own command format.
class StoredList {
public:
    void Build(const n::Canvas& c) {
        const u32 need = u32(c.verts.size() * 12 + (c.verts.size() / kChunk + 1) * 3 + 127) & ~31u;
        if (need > mRoom) {
            free(mData);
            mRoom = need + need / 4;
            mRoom = (mRoom + 31) & ~31u;
            mData = memalign(32, mRoom);
        }
        mSize = 0;
        if (!mData) { mRoom = 0; return; }
        DCInvalidateRange(mData, mRoom);
        GX_BeginDispList(mData, mRoom);
        Send(c);
        mSize = GX_EndDispList();
    }
    void Draw() const { if (mSize) GX_CallDispList(mData, mSize); }

    static constexpr size_t kChunk = 65532;     // vertices per draw, a multiple of 3
    static void Send(const n::Canvas& c) {
        for (size_t at = 0; at < c.verts.size(); at += kChunk) {
            const size_t left = c.verts.size() - at, count = left < kChunk ? left : kChunk;
            GX_Begin(GX_TRIANGLES, GX_VTXFMT1, u16(count));
            for (size_t i = at; i < at + count; i++) {
                const n::Vertex& v = c.verts[i];
                GX_Position2f32(v.x, v.y);
                GX_Color1u32(v.rgba);
            }
            GX_End();
        }
    }
private:
    void* mData = nullptr;
    u32 mRoom = 0, mSize = 0;
};

void LoadSave() {
    uint8_t raw[n::SaveData::kBytes];
    if (FILE* f = fopen(kSavePath, "rb")) {
        const size_t got = fread(raw, 1, sizeof raw, f);
        fclose(f);
        sGame->save.Read(raw, got);
    }
}

void StoreSave() {
    uint8_t raw[n::SaveData::kBytes];
    sGame->save.Write(raw);
    mkdir("sd:/apps", 0777);
    mkdir(kSaveDir, 0777);
    // Written beside the old one first, so pulling the plug cannot lose both.
    FILE* f = fopen(kSaveNew, "wb");
    if (!f) return;
    const bool ok = fwrite(raw, 1, sizeof raw, f) == sizeof raw;
    if (fclose(f) == 0 && ok) {
        remove(kSavePath);
        rename(kSaveNew, kSavePath);
    }
}

}  // namespace

class GameWidget : public Widget {
public:
    DECLARE_NODE(GameWidget, Widget);

    virtual void Tick(float dt) override {
        Widget::Tick(dt);
        if (!sGame) return;
        const u64 t0 = gettime();
        // The game runs at 60 ticks a second. A 50 Hz PAL picture gets the
        // missing ten back by running two ticks on every fifth frame.
        const bool pal50 = (GetEngineState()->mSystem.mGxRmode.viTVMode >> 2) == VI_PAL;
        mOwed += pal50 ? 6 : 5;
        const n::Pad* pads = Controls::Read(sGame->save.coop ? 2 : 1);
        for (; mOwed >= 5; mOwed -= 5) {
            sGame->Tick(pads);
            Sound::Update(*sGame);
        }
        if (sGame->saveDirty) {
            sGame->saveDirty = false;
            StoreSave();
        }
        if (sGame->quit) Quit();
        mTickTime = ticks_to_microsecs(gettime() - t0);
    }

    // The engine only draws nodes that name themselves here; a bare Widget does not.
    virtual DrawData GetDrawData() override {
        DrawData data = {};
        data.mNode = this;
        return data;
    }

    virtual void Render() override {
        if (!sGame) return;
        const u64 t0 = gettime();
        const bool wide = CONF_GetAspectRatio() == CONF_ASPECT_16_9;
        constexpr float W = n::View::kWidth, H = n::View::kHeight;
        const float halfH = H / 2 / kSafe, halfW = halfH * 4 / 3 * (wide ? 4.0f / 3 : 1);
        for (n::Canvas* c : {&mLayers.under, &mLayers.back, &mLayers.over, &mLayers.front, &mLayers.walls, &mInterface})
            c->minStroke = H / kSafe / 480;

        Mtx44 projection;
        guOrtho(projection, H / 2 - halfH, H / 2 + halfH, W / 2 - halfW, W / 2 + halfW, -100, 100);
        GX_LoadProjectionMtx(projection, GX_ORTHOGRAPHIC);
        Mtx identity;
        guMtxIdentity(identity);
        GX_LoadPosMtxImm(identity, GX_PNMTX0);
        GX_SetCurrentMtx(GX_PNMTX0);
        GX_ClearVtxDesc();
        GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
        GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
        GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_POS, GX_POS_XY, GX_F32, 0);
        GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
        GX_SetNumChans(1);
        GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
        GX_SetNumTexGens(0);
        GX_SetNumTevStages(1);
        GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
        GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_DISABLE, GX_COLOR0A0);
        GX_SetCullMode(GX_CULL_NONE);
        GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_OR, GX_ALWAYS, 0);
        GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
        GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);

        const n::View& view = sGame->view();
        mPaper.Clear();
        mPaper.Rect(W / 2 - halfW, H / 2 - halfH, halfW * 2, halfH * 2, 0x797988ff);    // same as the walls
        size_t triangles = 0;
        if (sGame->showLevel()) {
            mPaper.Rect(0, 0, W, H, n::View::kBackground);
            if (mWallsSeen != sGame->wallsVersion()) {
                mWallsSeen = sGame->wallsVersion();
                mLayers.walls.Clear();
                view.DrawTiles(mLayers.walls);
                mWalls.Build(mLayers.walls);
            }
            if (mStillSeen != view.stillVersion()) {
                mStillSeen = view.stillVersion();
                mLayers.under.Clear();
                mLayers.over.Clear();
                view.DrawStill(mLayers.under, mLayers.over);
                mUnder.Build(mLayers.under);
                mOver.Build(mLayers.over);
            }
            mLayers.back.Clear();
            mLayers.front.Clear();
            view.DrawMoving(mLayers.back, mLayers.front);
            StoredList::Send(mPaper);
            mUnder.Draw();
            StoredList::Send(mLayers.back);
            mOver.Draw();
            StoredList::Send(mLayers.front);
            mWalls.Draw();
            triangles = (mLayers.back.verts.size() + mLayers.front.verts.size()) / 3;
        } else {
            StoredList::Send(mPaper);
        }
        mInterface.Clear();
        sGame->DrawInterface(mInterface);
        if (sGame->showTiming) {
            char s[96];
            snprintf(s, sizeof s, "tick %u us  draw %u us  worst %u us  moving %u", unsigned(mTickTime), unsigned(mDrawTime), unsigned(mWorst), unsigned(triangles));
            mInterface.Rect(0, H - 48, W, 24, 0x202028e0);
            sArt.Text(mInterface, s, 24, H - 31, 16, 0xf4f4f8ff);
        }
        StoredList::Send(mInterface);
        mDrawTime = ticks_to_microsecs(gettime() - t0);
        if (mFrames++ % 300 == 0) mWorst = 0;
        if (mTickTime + mDrawTime > mWorst) mWorst = mTickTime + mDrawTime;
    }

private:
    n::View::Layers mLayers;
    n::Canvas mPaper, mInterface;
    StoredList mWalls, mUnder, mOver;
    uint32_t mWallsSeen = 0, mStillSeen = 0, mFrames = 0;
    u64 mTickTime = 0, mDrawTime = 0, mWorst = 0;
    int mOwed = 0;
};
DEFINE_NODE(GameWidget, Widget);

void OctPreInitialize(EngineConfig& config) {
    GetEngineState()->mStandalone = true;
    config.mWindowWidth = 640;
    config.mWindowHeight = 480;
    // Everything is inside the program: no engine project, assets or scripts to look for.
    config.mUseAssetRegistry = true;
}

void OctPostInitialize() {
    if (!sArt.Load(data_art, size_t(data_art_end - data_art))) { LogError("art data is damaged"); return; }
    static n::Game* made = new n::Game(sArt);        // built after the art is there
    if (!made->Load(data_levels, size_t(data_levels_end - data_levels), data_replays, size_t(data_replays_end - data_replays))) {
        LogError("level data is damaged");
        return;
    }
    // The engine's own overlays draw with textures this game does not carry.
    Renderer::Get()->EnableConsole(false);
    Renderer::Get()->EnableStatsOverlay(false);
    Renderer::Get()->Enable3dRendering(false);
    sGame = made;
    LoadSave();
    Sound::Start();
    gGameReadsGcPads = true;
    Controls::Start();
    GetWorld(0)->SetRootNode(GetWorld(0)->SpawnNode<GameWidget>());
}

void OctPreUpdate() {}
void OctPostUpdate() {}
void OctPreShutdown() { sGame = nullptr; }
void OctPostShutdown() {}
