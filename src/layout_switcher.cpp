#include "layout_switcher.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <vector>

namespace layout_switcher {

namespace {

Lang langFromLangId(LANGID id) {
    switch (PRIMARYLANGID(id)) {
        case LANG_RUSSIAN: return Lang::Ru;
        case LANG_ENGLISH: return Lang::En;
        default: return Lang::En;
    }
}

} // namespace

HKL currentForegroundHKL() {
    HWND fg = GetForegroundWindow();
    if (fg) {
        DWORD tid = GetWindowThreadProcessId(fg, nullptr);
        if (tid) {
            HKL hkl = GetKeyboardLayout(tid);
            if (hkl) return hkl;
        }
    }
    return GetKeyboardLayout(0);
}

Lang langOf(HKL hkl) {
    LANGID id = LOWORD(reinterpret_cast<ULONG_PTR>(hkl));
    return langFromLangId(id);
}

bool isRu(HKL hkl) { return langOf(hkl) == Lang::Ru; }
bool isEn(HKL hkl) { return langOf(hkl) == Lang::En; }

HKL findLayoutFor(Lang lang) {
    int count = GetKeyboardLayoutList(0, nullptr);
    if (count > 0) {
        std::vector<HKL> layouts(static_cast<size_t>(count));
        int got = GetKeyboardLayoutList(count, layouts.data());
        for (int i = 0; i < got; ++i) {
            HKL hkl = layouts[static_cast<size_t>(i)];
            LANGID id = LOWORD(reinterpret_cast<ULONG_PTR>(hkl));
            if (PRIMARYLANGID(id) == (lang == Lang::Ru ? LANG_RUSSIAN : LANG_ENGLISH))
                return hkl;
        }
    }
    // Not currently loaded: try to load the default one for the language.
    const wchar_t* klid = (lang == Lang::Ru) ? L"00000419" : L"00000409";
    return LoadKeyboardLayoutW(klid, 0);
}

bool switchToInWindow(HWND hwnd, HKL hkl) {
    if (!hwnd || !hkl) return false;
    return PostMessageW(hwnd, WM_INPUTLANGCHANGEREQUEST, 0,
                        reinterpret_cast<LPARAM>(hkl)) != FALSE;
}

bool switchToHKL(HKL hkl) {
    if (!hkl) return false;
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    HKL cur = currentForegroundHKL();
    if (cur == hkl) return true;
    return switchToInWindow(fg, hkl);
}

bool switchToLang(Lang lang) {
    HKL target = findLayoutFor(lang);
    return switchToHKL(target);
}

} // namespace layout_switcher
