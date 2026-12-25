#include "keyboard_hook.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "converter.h"
#include "injector.h"
#include "unicode_case.h"

KeyboardHook* KeyboardHook::s_instance = nullptr;

bool KeyboardHook::isWordChar(wchar_t c) {
    // Layout punctuation (".", ",", "/", "[", ...) belongs to the current
    // token so that words mistyped in the other layout ("ufl.rf" -> "гадюка")
    // are analyzed and converted as a whole instead of being split.
    return uc::isLetter(c) || (c >= L'0' && c <= L'9') ||
           converter::isLayoutSymbol(c);
}

bool KeyboardHook::classifyBoundary(wchar_t c) const {
    // Any printable non-alphanumeric character (space, punctuation, symbols)
    // closes the current word.
    return c >= 0x20 && c != 0x7F && !isWordChar(c);
}

bool KeyboardHook::isResetKey(unsigned vk) const {
    switch (vk) {
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
        case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
        case VK_DELETE: case VK_ESCAPE: case VK_INSERT:
            return true;
        default:
            return false;
    }
}

bool KeyboardHook::isModifierOnlyKey(unsigned vk) const {
    switch (vk) {
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
        case VK_MENU: case VK_LMENU: case VK_RMENU:
        case VK_LWIN: case VK_RWIN:
        case VK_CAPITAL: case VK_NUMLOCK: case VK_SCROLL:
            return true;
        default:
            return false;
    }
}

void KeyboardHook::push(HookEvent&& ev) {
    events_.push_back(std::move(ev));
    if (notifyWnd_) PostMessageW(notifyWnd_, notifyMsg_, 0, 0);
}

bool KeyboardHook::popEvent(HookEvent& out) {
    if (events_.empty()) return false;
    out = std::move(events_.front());
    events_.pop_front();
    return true;
}

void KeyboardHook::resetBufferWithUndoInvalidation() {
    if (buffer_) buffer_->reset();
    if (activity_) activity_(HookActivity{HookActivity::Kind::Reset, 0});
}

bool KeyboardHook::install(HWND notifyWnd, unsigned notifyMsg, InputBuffer* buffer,
                           Activity activity) {
    notifyWnd_ = notifyWnd;
    notifyMsg_ = notifyMsg;
    buffer_ = buffer;
    activity_ = std::move(activity);
    s_instance = this;
    HHOOK kb = SetWindowsHookExW(WH_KEYBOARD_LL, hookProcStatic,
                                 GetModuleHandleW(nullptr), 0);
    hook_ = kb;
    if (kb) {
        HHOOK ms = SetWindowsHookExW(WH_MOUSE_LL, mouseHookProcStatic,
                                     GetModuleHandleW(nullptr), 0);
        mouseHook_ = ms; // best-effort: without it clicks do not reset undo
    }
    return kb != nullptr;
}

bool KeyboardHook::reinstall() {
    if (!s_instance) return false;
    if (mouseHook_) {
        UnhookWindowsHookEx(static_cast<HHOOK>(mouseHook_));
        mouseHook_ = nullptr;
    }
    if (hook_) {
        UnhookWindowsHookEx(static_cast<HHOOK>(hook_));
        hook_ = nullptr;
    }
    HHOOK kb = SetWindowsHookExW(WH_KEYBOARD_LL, hookProcStatic,
                                 GetModuleHandleW(nullptr), 0);
    hook_ = kb;
    if (kb) {
        HHOOK ms = SetWindowsHookExW(WH_MOUSE_LL, mouseHookProcStatic,
                                     GetModuleHandleW(nullptr), 0);
        mouseHook_ = ms;
    }
    return kb != nullptr;
}

void KeyboardHook::uninstall() {
    if (mouseHook_) {
        UnhookWindowsHookEx(static_cast<HHOOK>(mouseHook_));
        mouseHook_ = nullptr;
    }
    if (hook_) {
        UnhookWindowsHookEx(static_cast<HHOOK>(hook_));
        hook_ = nullptr;
    }
    if (s_instance == this) s_instance = nullptr;
    ctrlPauseDown_ = false;
    events_.clear();
}

long long __stdcall KeyboardHook::hookProcStatic(int nCode, unsigned long long wParam,
                                                 long long lParam) {
    if (s_instance) return s_instance->hookProc(nCode, wParam, lParam);
    return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                          static_cast<LPARAM>(lParam));
}

long long __stdcall KeyboardHook::mouseHookProcStatic(int nCode, unsigned long long wParam,
                                                      long long lParam) {
    if (s_instance) return s_instance->mouseHookProc(nCode, wParam, lParam);
    return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                          static_cast<LPARAM>(lParam));
}

long long KeyboardHook::mouseHookProc(int nCode, unsigned long long wParam, long long lParam) {
    if (nCode == HC_ACTION) {
        const MSLLHOOKSTRUCT* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        if (m->dwExtraInfo != static_cast<ULONG_PTR>(KEYSWITCH_INJECT_TAG)) {
            bool buttonDown = (wParam == WM_LBUTTONDOWN || wParam == WM_RBUTTONDOWN ||
                               wParam == WM_MBUTTONDOWN || wParam == WM_XBUTTONDOWN);
            if (buttonDown) {
                resetBufferWithUndoInvalidation();
                HookEvent ev;
                ev.kind = HookEvent::Kind::Reset;
                push(std::move(ev));
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                          static_cast<LPARAM>(lParam));
}

long long KeyboardHook::hookProc(int nCode, unsigned long long wParam, long long lParam) {
    if (nCode != HC_ACTION)
        return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                              static_cast<LPARAM>(lParam));

    const KBDLLHOOKSTRUCT* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
    // Ignore our own injected events (prevents recursion).
    if (k->dwExtraInfo == static_cast<ULONG_PTR>(KEYSWITCH_INJECT_TAG))
        return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                              static_cast<LPARAM>(lParam));

    unsigned vk = k->vkCode;
    bool keyDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
    if (!keyDown) {
        if (vk == VK_PAUSE || vk == VK_CANCEL) ctrlPauseDown_ = false;
        return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                              static_cast<LPARAM>(lParam));
    }

    // Ignore transient NULL foreground windows (common during startup/focus
    // transitions): reset the token only when focus actually moves to another
    // window. Fall back to the last known window for layout resolution.
    HWND fg = GetForegroundWindow();
    if (!fg) fg = lastForeground_;
    if (fg && fg != lastForeground_) {
        lastForeground_ = fg;
        resetBufferWithUndoInvalidation();
        HookEvent ev;
        ev.kind = HookEvent::Kind::Reset;
        push(std::move(ev));
    }

    if (isModifierOnlyKey(vk))
        return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                              static_cast<LPARAM>(lParam));

    bool heldCtrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0 ||
                    vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL;
    bool heldAlt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0 ||
                   vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU;
    bool heldShift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    bool heldWin = (GetAsyncKeyState(VK_LWIN) & 0x8000) != 0 ||
                   (GetAsyncKeyState(VK_RWIN) & 0x8000) != 0;

    // Ctrl+Pause/Ctrl+Break is handled here because RegisterHotKey does not
    // receive it reliably (the key may be reported as VK_CANCEL).
    if (heldCtrl && !heldAlt && !heldShift && !heldWin &&
        (vk == VK_PAUSE || vk == VK_CANCEL)) {
        if (!ctrlPauseDown_) {
            ctrlPauseDown_ = true;
            HookEvent ev;
            ev.kind = HookEvent::Kind::UndoHotkey;
            push(std::move(ev));
        }
        return 1; // swallow Ctrl+Break
    }

    // Modifier combos are never analyzed and never invalidate the undo snapshot
    // (undo itself is delivered via HookEvent or WM_HOTKEY).
    if (heldCtrl || heldAlt || heldWin) {
        if (buffer_) buffer_->reset();
        return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                              static_cast<LPARAM>(lParam));
    }

    if (isResetKey(vk)) {
        resetBufferWithUndoInvalidation();
        HookEvent ev;
        ev.kind = HookEvent::Kind::Reset;
        push(std::move(ev));
        return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                              static_cast<LPARAM>(lParam));
    }

    if (vk == VK_BACK) {
        if (buffer_) buffer_->backspace();
        if (activity_) activity_(HookActivity{HookActivity::Kind::Backspace, 0});
        return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                              static_cast<LPARAM>(lParam));
    }

    // Resolve the character using the foreground thread's current layout.
    DWORD tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    HKL hkl = tid ? GetKeyboardLayout(tid) : GetKeyboardLayout(0);
    if (!hkl) hkl = GetKeyboardLayout(0);

    BYTE ks[256] = {};
    if (!GetKeyboardState(ks)) return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                                                     static_cast<LPARAM>(lParam));
    auto setAsync = [&](int key) {
        if (GetAsyncKeyState(key) & 0x8000) ks[key] |= 0x80;
        else ks[key] &= static_cast<BYTE>(~0x80);
    };
    setAsync(VK_SHIFT);
    setAsync(VK_LSHIFT);
    setAsync(VK_RSHIFT);
    if (GetKeyState(VK_CAPITAL) & 0x0001) ks[VK_CAPITAL] |= 0x01;
    else ks[VK_CAPITAL] &= static_cast<BYTE>(~0x01);
    ks[vk] |= 0x80;

    wchar_t buf[8] = {};
    int n = ToUnicodeEx(vk, k->scanCode, ks, buf, 8, 0x4 /* no state change */, hkl);
    if (n <= 0) {
        // Dead key or no character; let the system handle it.
        return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                              static_cast<LPARAM>(lParam));
    }

    for (int i = 0; i < n; ++i) {
        wchar_t ch = buf[i];
        if (ch == L'\r' || ch == L'\n' || ch == L'\t') {
            // Enter/Tab: control boundary. The caret may leave this line/tab
            // stop, so the previous undo snapshot is no longer safely
            // restorable (also cancels a pending deferred replacement).
            if (activity_) activity_(HookActivity{HookActivity::Kind::Reset, 0});
            // Swallow and let the UI thread decide (it re-injects the
            // separator when no conversion happens). No detector work is
            // allowed inside the low-level hook callback.
            if (buffer_ && !buffer_->empty()) {
                HookEvent ev;
                ev.kind = HookEvent::Kind::ControlBoundary;
                ev.word = buffer_->word();
                ev.previousWord = buffer_->lastWord();
                ev.previousSeparator = buffer_->lastSeparator();
                ev.separatorVk = vk;
                buffer_->reset();
                push(std::move(ev));
                return 1; // swallow, will be re-injected by UI thread
            }
            return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                                  static_cast<LPARAM>(lParam));
        }
        if (classifyBoundary(ch)) {
            if (activity_)
                activity_(HookActivity{HookActivity::Kind::Char, ch});
            if (buffer_) {
                HookEvent ev;
                ev.kind = HookEvent::Kind::PrintableBoundary;
                ev.separatorChar = ch;
                ev.previousWord = buffer_->lastWord();
                ev.previousSeparator = buffer_->lastSeparator();
                if (!buffer_->empty()) {
                    ev.word = buffer_->word();
                    buffer_->commitBoundary(ch);
                } else {
                    // A separator with no current word (for example a second
                    // space): still notify the UI so a pending final-letter
                    // insertion can be resolved, then forget the last token.
                    ev.wordlessBoundary = true;
                    buffer_->commitBoundary(0);
                }
                push(std::move(ev));
            }
            // Separator itself passes through untouched.
            return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                                  static_cast<LPARAM>(lParam));
        }
        if (isWordChar(ch)) {
            if (activity_)
                activity_(HookActivity{HookActivity::Kind::Char, ch});
            if (buffer_) buffer_->append(ch);
        }
        // Other control characters are ignored.
    }
    return CallNextHookEx(nullptr, nCode, static_cast<WPARAM>(wParam),
                          static_cast<LPARAM>(lParam));
}
