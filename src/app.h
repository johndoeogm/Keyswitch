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
    HWND foreground = nullptr;
    bool foregroundAllowed = true;
    bool injectOk = true;
    std::vector<Injection> replacements;
    std::vector<unsigned> keys;
    std::vector<HKL> layoutSwitches;
    int sounds = 0;
    int typoSounds = 0;
    int skipSounds = 0;
    int deferredTimers = 0;
};

class App {
public:
    struct ActionPlan {
        bool act = false;
        ActionKind kind = ActionKind::None;
        bool layoutSwitch = false;
        bool insertsAtEnd = false;
        bool typoSkipped = false;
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
    HWND foregroundWindow() const;
    bool sendReplacement(size_t backspaces, const std::wstring& text,
                         wchar_t trailingChar, unsigned trailingVk,
                         bool releaseModifiers = false);
    bool sendKey(unsigned vk);
    void switchLayout(HKL hkl);
    void playFeedback();
    void playTypoFeedback();
    void playSkipFeedback();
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
        HookEvent ev;
        ActionPlan plan;
        HWND foreground = nullptr;
        // Explicit fragment replacement used for pending final insertions and
        // split-pair corrections ("первы йраз" -> "первый раз").
        bool custom = false;
        size_t customBackspaces = 0;
        std::wstring customText;
        wchar_t customTrailingChar = 0;
        std::wstring undoOriginal;
        std::wstring undoReplaced;
        wchar_t undoOriginalTrailing = 0;
        wchar_t undoReplacedTrailing = 0;
        std::wstring lastWordAfter;
        wchar_t lastSeparatorAfter = 0;
    };
    DeferredBoundary deferred_;
    struct PendingFinalInsertion {
        bool active = false;
        std::wstring originalWord;
        std::wstring correctedWord;
        wchar_t separator = L' ';
        HWND foreground = nullptr;
    };
    PendingFinalInsertion pendingInsertion_;
    AppTestHooks* testHooks_ = nullptr;
    bool hotkeysRegistered_ = false;
    bool hotkeyConvertOk_ = false;
    bool hotkeyUndoOk_ = false;
    bool settingsOpen_ = false;
    bool saveWarned_ = false;
};
