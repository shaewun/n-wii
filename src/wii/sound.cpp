#include "sound.h"
#include <asndlib.h>
#include <gccore.h>
#include <string.h>

extern "C" const uint8_t data_sounds[], data_sounds_end[];

namespace {
constexpr int kRate = 32000, kSkidVoice = 0, kSlideVoice = 1, kGoldVoice = 2, kFirstFree = 4, kVoices = 16;
struct Entry { uint32_t id, offset, bytes; };

const Entry* Find(uint32_t id) {
    const Entry* e = reinterpret_cast<const Entry*>(data_sounds + 4);
    for (int i = 0, c = data_sounds[0] << 8 | data_sounds[1]; i < c; i++)
        if (e[i].id == id) return &e[i];
    return nullptr;
}

void Play(int voice, uint32_t id, float volume, bool loop) {
    const Entry* e = Find(id);
    if (!e) return;
    void* pcm = const_cast<uint8_t*>(data_sounds + e->offset);
    const int v = int(volume * MAX_VOLUME);
    if (loop) ASND_SetInfiniteVoice(voice, VOICE_MONO_16BIT, kRate, 0, pcm, int(e->bytes), v, v);
    else ASND_SetVoice(voice, VOICE_MONO_16BIT, kRate, 0, pcm, int(e->bytes), v, v, nullptr);
}

void Loop(int voice, int id, float volume) {
    static bool on[2];
    if (volume > 0.01f) {
        const int v = int(volume * MAX_VOLUME * 0.5f);
        if (!on[voice]) Play(voice, uint32_t(id), volume * 0.5f, true);
        else ASND_ChangeVolumeVoice(voice, v, v);
        on[voice] = true;
    } else if (on[voice]) {
        ASND_StopVoice(voice);
        on[voice] = false;
    }
}
}  // namespace

void Sound::Start() {
    DCFlushRange(const_cast<uint8_t*>(data_sounds), u32(data_sounds_end - data_sounds));
    ASND_Pause(0);
}

void Sound::Update(const n::Game& g) {
    static int next = kFirstFree, gold = 0;
    if (g.silent()) {
        Loop(kSkidVoice, 0, 0);
        Loop(kSlideVoice, 0, 0);
        return;
    }
    const n::View& v = g.view();
    const bool running = g.mode() == n::Game::Mode::Playing || g.mode() == n::Game::Mode::After;
    Loop(kSkidVoice, v.skidSound(), running ? v.skidVolume() : 0);
    Loop(kSlideVoice, v.slideSound(), running ? v.slideVolume() : 0);
    if (!running) return;
    for (int id : v.sounds()) {
        if (id == -1) {                     // gold: two voices taking turns, a quarter as loud
            Play(kGoldVoice + gold, uint32_t(data_sounds[2] << 8 | data_sounds[3]), 0.25f, false);
            gold ^= 1;
            continue;
        }
        for (int tries = 0; tries < kVoices - kFirstFree; tries++) {
            const int voice = next;
            next = next + 1 < kVoices ? next + 1 : kFirstFree;
            if (ASND_StatusVoice(voice) == SND_UNUSED || tries == kVoices - kFirstFree - 1) { Play(voice, uint32_t(id), 0.5f, false); break; }
        }
    }
}
