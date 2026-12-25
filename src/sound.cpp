#include "sound.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include "resource.h"

namespace sound {

namespace {
HINSTANCE g_instance = nullptr;
const void* g_wave = nullptr;
const void* g_typoWave = nullptr;
const void* g_skipWave = nullptr;

const void* loadWaveResource(const wchar_t* id) {
    if (!g_instance) return nullptr;
    // PlaySound's SND_RESOURCE only looks up resources of type WAVE, while the
    // embedded file is stored as RCDATA. Load the image ourselves and play it
    // from memory (the resource stays mapped for the lifetime of the module).
    HRSRC res = FindResourceW(g_instance, id, RT_RCDATA);
    if (!res) return nullptr;
    HGLOBAL handle = LoadResource(g_instance, res);
    if (!handle) return nullptr;
    return LockResource(handle);
}

void playWave(const void* wave) {
    if (!wave) return;
    PlaySoundW(static_cast<LPCWSTR>(wave), nullptr,
               SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
}

void init(void* hInstance) {
    g_instance = static_cast<HINSTANCE>(hInstance);
    g_wave = loadWaveResource(MAKEINTRESOURCEW(IDR_SOUND_WAV));
    g_typoWave = loadWaveResource(MAKEINTRESOURCEW(IDR_SOUND_TYPO));
    g_skipWave = loadWaveResource(MAKEINTRESOURCEW(IDR_SOUND_SKIP));
}

void play() {
    playWave(g_wave);
}

void playTypo() {
    playWave(g_typoWave);
}

void playSkip() {
    playWave(g_skipWave);
}

} // namespace sound
