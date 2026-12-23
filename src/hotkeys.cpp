#include "hotkeys.h"

#include <vector>

#include "unicode_case.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

const wchar_t* vkName(unsigned vk) {
    switch (vk) {
        case VK_PAUSE: return L"PAUSE";
        case VK_SPACE: return L"SPACE";
        case VK_RETURN: return L"ENTER";
        case VK_TAB: return L"TAB";
        case VK_ESCAPE: return L"ESC";
        case VK_INSERT: return L"INSERT";
        case VK_DELETE: return L"DELETE";
        case VK_HOME: return L"HOME";
        case VK_END: return L"END";
        case VK_PRIOR: return L"PGUP";
        case VK_NEXT: return L"PGDN";
        case VK_LEFT: return L"LEFT";
        case VK_RIGHT: return L"RIGHT";
        case VK_UP: return L"UP";
        case VK_DOWN: return L"DOWN";
        case VK_F1: return L"F1";
        case VK_F2: return L"F2";
        case VK_F3: return L"F3";
        case VK_F4: return L"F4";
        case VK_F5: return L"F5";
        case VK_F6: return L"F6";
        case VK_F7: return L"F7";
        case VK_F8: return L"F8";
        case VK_F9: return L"F9";
        case VK_F10: return L"F10";
        case VK_F11: return L"F11";
        case VK_F12: return L"F12";
        default: return nullptr;
    }
}

bool nameToVk(const std::wstring& name, unsigned& vk) {
    static const struct {
        const wchar_t* name;
        unsigned vk;
    } table[] = {
        {L"PAUSE", VK_PAUSE}, {L"SPACE", VK_SPACE}, {L"ENTER", VK_RETURN},
        {L"TAB", VK_TAB}, {L"ESC", VK_ESCAPE}, {L"INSERT", VK_INSERT},
        {L"DELETE", VK_DELETE}, {L"HOME", VK_HOME}, {L"END", VK_END},
        {L"PGUP", VK_PRIOR}, {L"PGDN", VK_NEXT}, {L"LEFT", VK_LEFT},
        {L"RIGHT", VK_RIGHT}, {L"UP", VK_UP}, {L"DOWN", VK_DOWN},
        {L"F1", VK_F1}, {L"F2", VK_F2}, {L"F3", VK_F3}, {L"F4", VK_F4},
        {L"F5", VK_F5}, {L"F6", VK_F6}, {L"F7", VK_F7}, {L"F8", VK_F8},
        {L"F9", VK_F9}, {L"F10", VK_F10}, {L"F11", VK_F11}, {L"F12", VK_F12},
    };
    for (const auto& e : table) {
        if (name == e.name) {
            vk = e.vk;
            return true;
        }
    }
    if (name.size() == 1) {
        wchar_t c = uc::toUpper(name[0]);
        if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9')) {
            vk = static_cast<unsigned>(c);
            return true;
        }
    }
    if (name.size() > 3 && name[0] == L'V' && name[1] == L'K' && name[2] == L'_') {
        // VK_0xNN or decimal
        std::wstring num = name.substr(3);
        wchar_t* end = nullptr;
        unsigned long v = wcstoul(num.c_str(), &end, 0);
        if (end && *end == 0 && v > 0 && v <= 0xFF) {
            vk = static_cast<unsigned>(v);
            return true;
        }
    }
    return false;
}

} // namespace

Hotkey defaultHotkeyConvert() {
    Hotkey hk;
    hk.vk = VK_PAUSE;
    return hk;
}

Hotkey defaultHotkeyUndo() {
    Hotkey hk;
    hk.vk = VK_PAUSE;
    hk.ctrl = true;
    hk.shift = false;
    return hk;
}

bool isCtrlPauseHotkey(const Hotkey& hk) {
    return hk.vk == VK_PAUSE && hk.ctrl && !hk.alt && !hk.shift && !hk.win;
}

std::wstring hotkeyToString(const Hotkey& hk) {
    if (!hk.valid()) return L"";
    std::wstring out;
    if (hk.ctrl) out += L"CTRL+";
    if (hk.alt) out += L"ALT+";
    if (hk.shift) out += L"SHIFT+";
    if (hk.win) out += L"WIN+";
    const wchar_t* nm = vkName(hk.vk);
    if (nm) {
        out += nm;
    } else if ((hk.vk >= 'A' && hk.vk <= 'Z') ||
               (hk.vk >= '0' && hk.vk <= '9')) {
        out.push_back(static_cast<wchar_t>(hk.vk));
    } else {
        wchar_t buf[32];
        swprintf(buf, 32, L"VK_0x%02X", hk.vk);
        out += buf;
    }
    return out;
}

bool hotkeyFromString(const std::wstring& text, Hotkey& out) {
    Hotkey hk;
    std::wstring upper;
    upper.reserve(text.size());
    for (wchar_t c : text) {
        if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n') continue;
        upper.push_back(uc::toUpper(c));
    }
    if (upper.empty()) return false;

    size_t pos = 0;
    while (true) {
        size_t plus = upper.find(L'+', pos);
        std::wstring part = (plus == std::wstring::npos)
                                ? upper.substr(pos)
                                : upper.substr(pos, plus - pos);
        if (part.empty()) return false;
        if (part == L"CTRL" || part == L"CONTROL") hk.ctrl = true;
        else if (part == L"ALT") hk.alt = true;
        else if (part == L"SHIFT") hk.shift = true;
        else if (part == L"WIN") hk.win = true;
        else {
            unsigned vk = 0;
            if (!nameToVk(part, vk)) return false;
            hk.vk = vk;
        }
        if (plus == std::wstring::npos) break;
        pos = plus + 1;
    }
    if (!hk.valid()) return false;
    out = hk;
    return true;
}

bool registerHotkey(HWND hwnd, int id, const Hotkey& hk) {
    if (!hwnd || !hk.valid()) return false;
    // Ctrl+Pause/Ctrl+Break is handled in the low-level keyboard hook:
    // RegisterHotKey does not reliably receive it (Ctrl+Break may arrive as
    // VK_CANCEL instead of VK_PAUSE).
    if (isCtrlPauseHotkey(hk)) return true;
    UINT mods = 0;
    if (hk.ctrl) mods |= MOD_CONTROL;
    if (hk.alt) mods |= MOD_ALT;
    if (hk.shift) mods |= MOD_SHIFT;
    if (hk.win) mods |= MOD_WIN;
    // Pause/Break and other extended keys work as-is.
    return RegisterHotKey(hwnd, id, mods, hk.vk) != FALSE;
}

void unregisterHotkey(HWND hwnd, int id) {
    if (hwnd) UnregisterHotKey(hwnd, id);
}
