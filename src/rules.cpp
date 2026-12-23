#include "rules.h"

#include <string>

#include "converter.h"
#include "unicode_case.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace rules {

namespace {

bool isCyr(wchar_t c) { return c >= 0x0400 && c <= 0x04FF; }
bool isLat(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
}

} // namespace

bool fixDoubleCapital(const std::wstring& word, std::wstring& fixed) {
    if (word.size() < 3) return false;
    wchar_t c0 = word[0], c1 = word[1], c2 = word[2];
    bool sameScript =
        (isCyr(c0) && isCyr(c1) && isCyr(c2)) ||
        (isLat(c0) && isLat(c1) && isLat(c2));
    if (!sameScript) return false;
    if (!uc::isUpper(c0) || !uc::isUpper(c1) || !uc::isLower(c2))
        return false;
    // Do not touch words that contain more capitals later (abbreviation-like).
    for (size_t i = 3; i < word.size(); ++i) {
        if (uc::isUpper(word[i])) return false;
    }
    fixed = word;
    fixed[1] = uc::toLower(c1);
    return fixed != word;
}

bool hasForbiddenTokenChars(const std::wstring& word) {
    if (word.empty()) return true;
    for (wchar_t c : word) {
        if (c >= L'0' && c <= L'9') return true;
        if (isCyr(c) || isLat(c)) continue;
        // Layout punctuation is part of mistyped words ("ufl.rf"), so it is
        // allowed here and filtered more precisely below.
        if (converter::isLayoutSymbol(c)) continue;
        return true;
    }
    return false;
}

bool isUrlLikeToken(const std::wstring& word) {
    std::wstring lower;
    lower.reserve(word.size());
    for (wchar_t c : word) lower.push_back(uc::toLower(c));
    if (lower.find(L"http") != std::wstring::npos) return true;
    if (lower.find(L"www") != std::wstring::npos) return true;
    if (lower.find(L"://") != std::wstring::npos) return true;
    if (lower.find(L'@') != std::wstring::npos) return true;
    // A trailing "/" may be a Russian period typed in the wrong layout
    // ("ghbdtn/" -> "привет."); any other slash means a path or URL.
    size_t slash = lower.find(L'/');
    if (slash != std::wstring::npos && slash != lower.size() - 1) return true;
    if (lower.find(L'\\') != std::wstring::npos) return true;
    return false;
}

bool isSafeForAutoSwitch(const std::wstring& word) {
    if (word.size() < 2) return false;
    if (hasForbiddenTokenChars(word)) return false;
    if (isUrlLikeToken(word)) return false;
    bool hasLetter = false;
    bool hasConvertibleSymbol = false;
    for (wchar_t c : word) {
        if (isCyr(c) || isLat(c)) {
            hasLetter = true;
            continue;
        }
        if (!converter::isLayoutSymbol(c)) return false;
        // Symbol-only words such as "`;" (ёж) or "." (ю) are valid candidates.
        if (isCyr(converter::mapChar(c, Lang::En, Lang::Ru)))
            hasConvertibleSymbol = true;
    }
    return hasLetter || hasConvertibleSymbol;
}

bool isSafeForManualSwitch(const std::wstring& word) {
    if (word.empty()) return false;
    if (word.size() == 1 && !isCyr(word[0]) && !isLat(word[0])) return false;
    if (hasForbiddenTokenChars(word)) return false;
    if (isUrlLikeToken(word)) return false;
    bool hasLetter = false;
    bool hasConvertibleSymbol = false;
    for (wchar_t c : word) {
        if (isCyr(c) || isLat(c)) {
            hasLetter = true;
            continue;
        }
        if (!converter::isLayoutSymbol(c)) return false;
        if (isCyr(converter::mapChar(c, Lang::En, Lang::Ru)))
            hasConvertibleSymbol = true;
    }
    return hasLetter || hasConvertibleSymbol;
}

bool isPasswordField(HWND foreground) {
    if (!foreground) return false;
    DWORD tid = GetWindowThreadProcessId(foreground, nullptr);
    if (tid == 0) return false;
    GUITHREADINFO gti{};
    gti.cbSize = sizeof(gti);
    if (!GetGUIThreadInfo(tid, &gti)) return false;
    HWND focus = gti.hwndFocus ? gti.hwndFocus : foreground;
    if (!focus) return false;

    wchar_t cls[128] = {};
    if (GetClassNameW(focus, cls, 128) == 0) return false;

    // Classic Edit control and RichEdit variants (case-insensitive: e.g.
    // "Edit", "WindowsForms10.EDIT...", "RichEdit20W").
    wchar_t lower[128] = {};
    for (size_t i = 0; i < 127 && cls[i]; ++i) {
        wchar_t c = cls[i];
        lower[i] = (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
    }
    if (wcsstr(lower, L"edit") != nullptr) {
        LONG_PTR style = GetWindowLongPtrW(focus, GWL_STYLE);
        if (style & ES_PASSWORD) return true;
        DWORD_PTR res = 0;
        if (SendMessageTimeoutW(focus, EM_GETPASSWORDCHAR, 0, 0,
                                SMTO_ABORTIFHUNG | SMTO_BLOCK, 40, &res)) {
            if (res != 0) return true;
        }
    }
    return false;
}

bool isFullscreenApp(HWND foreground) {
    if (!foreground) return true;
    wchar_t cls[128] = {};
    if (GetClassNameW(foreground, cls, 128) == 0) return true;
    // Desktop/shell windows: never convert there.
    if (lstrcmpW(cls, L"Progman") == 0 || lstrcmpW(cls, L"WorkerW") == 0 ||
        lstrcmpW(cls, L"Shell_TrayWnd") == 0 || lstrcmpW(cls, L"Shell_SecondaryTrayWnd") == 0)
        return true;

    RECT wr{};
    if (!GetWindowRect(foreground, &wr)) return false;
    HMONITOR mon = MonitorFromWindow(foreground, MONITOR_DEFAULTTONEAREST);
    if (!mon) return false;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return false;

    bool covers =
        wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top &&
        wr.right >= mi.rcMonitor.right && wr.bottom >= mi.rcMonitor.bottom;
    if (!covers) return false;

    LONG_PTR style = GetWindowLongPtrW(foreground, GWL_STYLE);
    bool hasCaption = ((style & WS_CAPTION) == WS_CAPTION);
    return !hasCaption;
}

bool isBlockedContext(HWND foreground) {
    if (!foreground) return true;
    if (isFullscreenApp(foreground)) return true;
    if (isPasswordField(foreground)) return true;
    return false;
}

} // namespace rules
