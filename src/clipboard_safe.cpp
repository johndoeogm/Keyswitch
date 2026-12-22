#include "clipboard_safe.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstring>

namespace clipboard_safe {

namespace {

bool openClipboardRetry() {
    for (int i = 0; i < 8; ++i) {
        if (OpenClipboard(nullptr)) return true;
        Sleep(8);
    }
    return false;
}

bool isHGlobalFormat(UINT fmt) {
    switch (fmt) {
        case CF_TEXT:
        case CF_OEMTEXT:
        case CF_UNICODETEXT:
        case CF_LOCALE:
        case CF_HDROP:
        case CF_DIB:
        case CF_DIBV5:
        case CF_PALETTE:
            return true;
        default:
            break;
    }
    if (fmt >= 0xC000) {
        // Registered (custom) formats are HGLOBAL-backed in practice.
        return true;
    }
    return false;
}

} // namespace

bool saveClipboard(SavedClipboard& out) {
    out = SavedClipboard{};
    if (!openClipboardRetry()) return false;
    out.captured = true;
    bool any = false;
    UINT fmt = 0;
    while ((fmt = EnumClipboardFormats(fmt)) != 0) {
        if (!isHGlobalFormat(fmt)) continue;
        HANDLE h = GetClipboardData(fmt);
        if (!h) continue;
        SIZE_T sz = GlobalSize(h);
        if (sz == 0) continue;
        void* p = GlobalLock(h);
        if (!p) continue;
        std::vector<unsigned char> data(sz);
        std::memcpy(data.data(), p, sz);
        GlobalUnlock(h);
        out.entries.emplace_back(static_cast<unsigned>(fmt), std::move(data));
        any = true;
    }
    out.wasEmpty = !any;
    CloseClipboard();
    return true;
}

bool restoreClipboard(const SavedClipboard& saved) {
    if (!saved.captured) return false;
    if (!openClipboardRetry()) return false;
    if (!EmptyClipboard()) {
        CloseClipboard();
        return false;
    }
    bool ok = true;
    for (const auto& e : saved.entries) {
        UINT fmt = static_cast<UINT>(e.first);
        const auto& bytes = e.second;
        HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes.size());
        if (!h) {
            ok = false;
            continue;
        }
        void* p = GlobalLock(h);
        if (!p) {
            GlobalFree(h);
            ok = false;
            continue;
        }
        std::memcpy(p, bytes.data(), bytes.size());
        GlobalUnlock(h);
        if (!SetClipboardData(fmt, h)) {
            GlobalFree(h);
            ok = false;
        }
    }
    CloseClipboard();
    return ok;
}

bool hasClipboardText() {
    return IsClipboardFormatAvailable(CF_UNICODETEXT) != FALSE;
}

bool readClipboardText(std::wstring& out) {
    out.clear();
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return false;
    if (!openClipboardRetry()) return false;
    bool ok = false;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(h));
        if (p) {
            SIZE_T chars = GlobalSize(h) / sizeof(wchar_t);
            std::wstring tmp;
            tmp.reserve(chars);
            for (SIZE_T i = 0; i < chars && p[i] != 0; ++i) tmp.push_back(p[i]);
            out = std::move(tmp);
            GlobalUnlock(h);
            ok = true;
        }
    }
    CloseClipboard();
    return ok;
}

bool setClipboardText(const std::wstring& text) {
    if (!openClipboardRetry()) return false;
    if (!EmptyClipboard()) {
        CloseClipboard();
        return false;
    }
    SIZE_T bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool ok = false;
    if (h) {
        wchar_t* p = static_cast<wchar_t*>(GlobalLock(h));
        if (p) {
            std::memcpy(p, text.c_str(), bytes);
            GlobalUnlock(h);
            if (SetClipboardData(CF_UNICODETEXT, h)) {
                ok = true;
            } else {
                GlobalFree(h);
            }
        } else {
            GlobalFree(h);
        }
    }
    CloseClipboard();
    return ok;
}

} // namespace clipboard_safe
