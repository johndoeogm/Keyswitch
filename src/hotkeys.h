#pragma once

#include <string>

struct Hotkey {
    unsigned vk = 0;
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool win = false;

    bool valid() const { return vk != 0; }
    bool operator==(const Hotkey& o) const {
        return vk == o.vk && ctrl == o.ctrl && alt == o.alt &&
               shift == o.shift && win == o.win;
    }
    bool operator!=(const Hotkey& o) const { return !(*this == o); }
};

Hotkey defaultHotkeyConvert();
Hotkey defaultHotkeyUndo();
bool isCtrlPauseHotkey(const Hotkey& hk);

std::wstring hotkeyToString(const Hotkey& hk);
bool hotkeyFromString(const std::wstring& text, Hotkey& out);

// Win32 registration helpers (hotkeys.cpp).
struct HWND__;
typedef HWND__* HWND;
bool registerHotkey(HWND hwnd, int id, const Hotkey& hk);
void unregisterHotkey(HWND hwnd, int id);
