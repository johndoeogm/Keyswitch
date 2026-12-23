#pragma once

#include <functional>
#include <deque>
#include <string>

#include "input_buffer.h"

struct HWND__;
typedef HWND__* HWND;

struct HookEvent {
    enum class Kind { PrintableBoundary, ControlBoundary, Reset, UndoHotkey };
    Kind kind = Kind::Reset;
    std::wstring word;          // word snapshot at boundary
    wchar_t separatorChar = 0;  // for printable boundary (space/punctuation)
    unsigned separatorVk = 0;   // for swallowed Enter/Tab boundary
};

// Low-level keyboard + mouse hooks. Only the installing (UI) thread touches
// its state (low-level hook callbacks are delivered through that thread's
// message loop).
class KeyboardHook {
public:
    using Predictor = std::function<bool(const std::wstring& word, unsigned vk)>;
    using Activity = std::function<void()>;

    bool install(HWND notifyWnd, unsigned notifyMsg, InputBuffer* buffer,
                 Predictor predictor, Activity activity);
    void uninstall();

    void setEnabled(bool e) { enabled_ = e; }
    bool enabled() const { return enabled_; }

    bool popEvent(HookEvent& out);

private:
    static KeyboardHook* s_instance;
    static long long __stdcall hookProcStatic(int nCode, unsigned long long wParam,
                                              long long lParam);
    long long hookProc(int nCode, unsigned long long wParam, long long lParam);

    static long long __stdcall mouseHookProcStatic(int nCode, unsigned long long wParam,
                                                   long long lParam);
    long long mouseHookProc(int nCode, unsigned long long wParam, long long lParam);

    void push(HookEvent&& ev);
    void resetBufferWithUndoInvalidation();
    bool classifyBoundary(wchar_t c) const;
    static bool isWordChar(wchar_t c);
    bool isResetKey(unsigned vk) const;
    bool isModifierOnlyKey(unsigned vk) const;

    void* hook_ = nullptr;
    void* mouseHook_ = nullptr;
    HWND notifyWnd_ = nullptr;
    unsigned notifyMsg_ = 0;
    InputBuffer* buffer_ = nullptr;
    Predictor predictor_;
    Activity activity_;
    bool enabled_ = false;

    std::deque<HookEvent> events_;

    HWND lastForeground_ = nullptr;
    bool ctrlPauseDown_ = false;
};
