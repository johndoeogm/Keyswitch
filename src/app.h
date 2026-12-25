#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>
#include <vector>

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
    // Printable characters typed by the user after the replaced text (kept in
    // RAM only) so undo/redo can restore the corrected word without losing
    // text typed after it.
    std::wstring tail;
    HWND foreground = nullptr;
};

// Test seam: records boundary effects instead of injecting real input,
// switching the real foreground layout or playing audio.
struct AppTestHooks {
    struct Injection {
        size_t backspaces = 0;
        std::wstring text;
        wchar_t trailingChar = 0;
        unsigned trailingVk = 0;
        bool releaseModifiers = false;
    };
    struct OverlayEvent {
        ActionKind kind = ActionKind::None;
        std::wstring original;
        std::wstring corrected;
        bool undo = false;
        bool skipped = false; // typo candidate was not corrected
    };
    HWND foreground = nullptr;
    bool foregroundAllowed = true;
    bool injectOk = true;
    std::vector<Injection> replacements;
    std::vector<unsigned> keys;
    std::vector<HKL> layoutSwitches;
    std::vector<OverlayEvent> overlays;
    int sounds = 0;
    int typoSounds = 0;
    int deferredTimers = 0;
};

class App {
public:
    struct ActionPlan {
        bool act = false;
        ActionKind kind = ActionKind::None;
        bool layoutSwitch = false;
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
    void onHookActivity(const HookActivity& activity);
    void invalidateUndo();
    void completeDeferredBoundary();
    void maintainHook();
    ActionPlan decideAction(const std::wstring& word, HWND fg);
    bool isAllowedForeground(HWND fg);
    HWND foregroundWindow() const;
    bool sendReplacement(size_t backspaces, const std::wstring& text,
                         wchar_t trailingChar, unsigned trailingVk,
                         bool releaseModifiers = false);
    bool sendKey(unsigned vk);
    void switchLayout(HKL hkl);
    void playFeedback();
    void playTypoFeedback();
    void notifyCorrection(ActionKind kind, const std::wstring& before,
                          const std::wstring& after, bool undoAction = false,
                          bool redoAction = false, bool skipped = false);
    void armDeferredTimer();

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
        bool cancelled = false;
        HookEvent ev;
        ActionPlan plan;
        HWND foreground = nullptr;
        // Characters typed after the boundary while the replacement timer is
        // pending (kept in RAM only).
        std::wstring typedAfter;
    };
    DeferredBoundary deferred_;
    AppTestHooks* testHooks_ = nullptr;
    bool hotkeysRegistered_ = false;
    bool hotkeyConvertOk_ = false;
    bool hotkeyUndoOk_ = false;
    bool settingsOpen_ = false;
    bool saveWarned_ = false;
};
