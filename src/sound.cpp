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
}

void init(void* hInstance) {
    g_instance = static_cast<HINSTANCE>(hInstance);
}

void play() {
    if (!g_instance) return;
    PlaySoundW(reinterpret_cast<LPCWSTR>(MAKEINTRESOURCEW(IDR_SOUND_WAV)),
               g_instance, SND_RESOURCE | SND_ASYNC | SND_NODEFAULT);
}

} // namespace sound
