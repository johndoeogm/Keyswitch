#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

#include "converter.h"
#include "input_buffer.h"
#include "keyboard_hook.h"
#include "settings.h"

constexpr UINT WM_APP_KEY_EVENT = WM_APP + 3;
constexpr UINT WM_APP_SHOW_SETTINGS = WM_APP + 4;

enum class ActionKind { None, DoubleCapital, Layout, Typo };

struct UndoSnapshot {
    bool valid = false;
    bool undone = false; // false: replacement is shown, true: original is shown
    std::wstring original;
    std::wstring replaced;
    HKL layoutBefore = nullptr;
    HKL layoutAfter = nullptr;
    wchar_t originalTrailing = 0;
    wchar_t replacedTrailing = 0;
    HWND foreground = nullptr;
};

class App {
public:
    struct ActionPlan {
        bool act = false;
        ActionKind kind = ActionKind::None;
        bool layoutSwitch = false;
        bool insertsAtEnd = false;
        std::wstring replacement;
        HKL before = nullptr;
        HKL after = nullptr;
        Lang target = Lang::En;
    };

    int run(HINSTANCE hInst);

private:
    friend struct AppTestAccess;

    static LRESULT CALLBACK wndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void processHookEvents();
    void processHookEvent(const HookEvent& ev);
    void completeDeferredBoundary();
    void maintainHook();
    ActionPlan decideAction(const std::wstring& word, HWND fg);
    bool isAllowedForeground(HWND fg);

    void handleTrayCommand(int cmd);
    void handleManualConvert();
    bool handleManualConvertSelection(HWND fg);
    void handleUndo();
    void showSettings();
    void applySettings(const Settings& next);
    void registerAllHotkeys(bool warn);
    void cleanup();

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    Settings settings_;
    InputBuffer buffer_;
    KeyboardHook hook_;
    UndoSnapshot undo_;
    struct DeferredBoundary {
        bool active = false;
        HookEvent ev;
        ActionPlan plan;
        HWND foreground = nullptr;
    };
    DeferredBoundary deferred_;
    bool hotkeysRegistered_ = false;
    bool hotkeyConvertOk_ = false;
    bool hotkeyUndoOk_ = false;
    bool settingsOpen_ = false;
    bool saveWarned_ = false;
};
