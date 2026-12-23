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
}

void init(void* hInstance) {
    g_instance = static_cast<HINSTANCE>(hInstance);
    g_wave = nullptr;
    if (!g_instance) return;
    // PlaySound's SND_RESOURCE only looks up resources of type WAVE, while the
    // embedded file is stored as RCDATA. Load the image ourselves and play it
    // from memory (the resource stays mapped for the lifetime of the module).
    HRSRC res = FindResourceW(g_instance, MAKEINTRESOURCEW(IDR_SOUND_WAV), RT_RCDATA);
    if (!res) return;
    HGLOBAL handle = LoadResource(g_instance, res);
    if (!handle) return;
    g_wave = LockResource(handle);
}

void play() {
    if (!g_wave) return;
    PlaySoundW(static_cast<LPCWSTR>(g_wave), nullptr,
               SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

} // namespace sound
