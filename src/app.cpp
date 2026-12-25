#include "app.h"

#include <windows.h>
#include <shellapi.h>

#include "autostart.h"
#include "clipboard_safe.h"
#include "converter.h"
#include "injector.h"
#include "layout_detector.h"
#include "layout_switcher.h"
#include "overlay_ui.h"
#include "resource.h"
#include "rules.h"
#include "ru_dictionary.h"
#include "settings.h"
#include "settings_ui.h"
#include "sound.h"
#include "tray_ui.h"
#include "typo_corrector.h"
#include "unicode_case.h"

namespace {
constexpr int ID_HOTKEY_CONVERT = 1;
constexpr int ID_HOTKEY_UNDO = 2;
constexpr wchar_t kHiddenClass[] = L"KeyswitchHiddenWnd";
constexpr UINT_PTR kTimerDeferred = 1;
constexpr UINT_PTR kTimerHookWatchdog = 2;
constexpr UINT kDeferredBoundaryDelayMs = 18;
constexpr UINT kHookWatchdogIntervalMs = 4000;
// Bound the RAM-only tail kept after a correction so undo never grows without
// limit if the user keeps typing for a long time.
constexpr size_t kMaxUndoTail = 256;

// Wait until the user releases the hotkey combination (and its trigger key)
// before injecting input. WM_HOTKEY arrives on key-down, so the modifiers are
// often still physically held; injecting backspace/text under held Ctrl/Shift
// would be misread as shortcuts.
void pumpHookMessages() {
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            PostQuitMessage(static_cast<int>(msg.wParam));
            return;
        }
        // Ignore hotkey repeats while waiting to avoid re-entering handlers.
        if (msg.message == WM_HOTKEY) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

bool isHotkeyDown(unsigned triggerVk) {
    if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0 ||
        (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0 ||
        (GetAsyncKeyState(VK_MENU) & 0x8000) != 0 ||
        (GetAsyncKeyState(VK_LWIN) & 0x8000) != 0 ||
        (GetAsyncKeyState(VK_RWIN) & 0x8000) != 0)
        return true;
    // Pause/Break does not repeat characters, and its async key state can be
    // unreliable; only modifiers need to be released before injecting text.
    if (!triggerVk || triggerVk == VK_PAUSE || triggerVk == VK_CANCEL) return false;
    return (GetAsyncKeyState(static_cast<int>(triggerVk)) & 0x8000) != 0;
}

void waitForHotkeyReleased(unsigned triggerVk) {
    for (int i = 0; i < 120; ++i) {
        // The low-level keyboard hook lives on this thread; pump its messages
        // so key-up events are processed instead of stalling until timeout.
        pumpHookMessages();
        if (!isHotkeyDown(triggerVk)) return;
        Sleep(5);
    }
}

bool hasConvertibleLayoutSymbol(const std::wstring& text) {
    for (wchar_t c : text) {
        if (!converter::isLayoutSymbol(c)) continue;
        wchar_t mapped = converter::mapChar(c, Lang::En, Lang::Ru);
        if (mapped >= 0x0400 && mapped <= 0x04FF) return true;
    }
    return false;
}

std::wstring lowerCopy(const std::wstring& s) {
    std::wstring out = s;
    for (wchar_t& c : out) c = uc::toLower(c);
    return out;
}

std::wstring upperCopy(const std::wstring& s) {
    std::wstring out = s;
    for (wchar_t& c : out) c = uc::toUpper(c);
    return out;
}

std::wstring applyWordCase(const std::wstring& original,
                           const std::wstring& candidateLower) {
    bool allUpper = true;
    bool allLower = true;
    for (wchar_t c : original) {
        if (!uc::isUpper(c)) allUpper = false;
        if (!uc::isLower(c)) allLower = false;
    }
    if (allUpper) return upperCopy(candidateLower);
    if (allLower) return candidateLower;
    if (!original.empty() && uc::isUpper(original[0])) {
        std::wstring out = candidateLower;
        if (!out.empty()) out[0] = uc::toUpper(out[0]);
        return out;
    }
    return candidateLower;
}

std::wstring truncateForOverlay(const std::wstring& s, size_t maxChars = 40) {
    if (s.size() <= maxChars) return s;
    if (maxChars <= 3) return s.substr(0, maxChars);
    return s.substr(0, maxChars - 3) + L"...";
}

std::wstring normalizeForOverlay(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t c : s) {
        if (c == L'\r' || c == L'\n' || c == L'\t') {
            if (!out.empty() && out.back() != L' ') out.push_back(L' ');
        } else {
            out.push_back(c);
        }
    }
    // trim spaces
    size_t a = 0;
    while (a < out.size() && out[a] == L' ') ++a;
    size_t b = out.size();
    while (b > a && out[b - 1] == L' ') --b;
    return out.substr(a, b - a);
}

std::wstring quoteForOverlay(const std::wstring& s) {
    return L"\x00AB" + s + L"\x00BB"; // « »
}

std::wstring formatCorrectionMessage(ActionKind kind, const std::wstring& before,
                                     const std::wstring& after, bool undoAction,
                                     bool redoAction, bool skipped) {
    const std::wstring from = truncateForOverlay(normalizeForOverlay(before));
    const std::wstring to = truncateForOverlay(normalizeForOverlay(after));

    if (skipped) {
        return L"Опечатка не исправлена: " + quoteForOverlay(from);
    }
    if (undoAction) {
        return L"Отмена: " + quoteForOverlay(from) + L" \x2192 " + quoteForOverlay(to);
    }
    if (redoAction) {
        return L"Повтор: " + quoteForOverlay(from) + L" \x2192 " + quoteForOverlay(to);
    }

    const wchar_t* label = L"Исправление";
    switch (kind) {
        case ActionKind::Layout:        label = L"Раскладка"; break;
        case ActionKind::Typo:          label = L"Опечатка"; break;
        case ActionKind::DoubleCapital: label = L"Регистр"; break;
        case ActionKind::None:          label = L"Конвертация"; break;
    }
    return std::wstring(label) + L": " + quoteForOverlay(from) + L" \x2192 " + quoteForOverlay(to);
}

} // namespace

int App::run(HINSTANCE hInst) {
    hInst_ = hInst;
    sound::init(hInst);
    overlay_ui::init(hInst);

    // Load settings (defaults if the file is missing/unreadable).
    loadSettingsFile(settingsFilePath(), settings_);
    // Registry is the source of truth for autostart state.
    settings_.autostart = isAutostartEnabled();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProcStatic;
    wc.hInstance = hInst;
    wc.lpszClassName = kHiddenClass;
    wc.hIcon = static_cast<HICON>(LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP)));
    if (!RegisterClassExW(&wc)) return 1;

    hwnd_ = CreateWindowExW(0, kHiddenClass, L"Keyswitch", WS_OVERLAPPEDWINDOW,
                            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                            nullptr, nullptr, hInst, this);
    if (!hwnd_) return 1;

    detector::warmUp();
    ru_dictionary::init(hInst);
    // The hook also feeds manual conversion/undo, so keep it active even when
    // both automatic features are disabled.
    hook_.setEnabled(true);
    if (!hook_.install(hwnd_, WM_APP_KEY_EVENT, &buffer_,
                       [this](const HookActivity& a) { onHookActivity(a); })) {
        // Without a hook auto-switching cannot work; the watchdog will retry,
        // and the tray still lets the user exit cleanly.
    }
    SetTimer(hwnd_, kTimerHookWatchdog, kHookWatchdogIntervalMs, nullptr);

    tray_ui::add(hwnd_, hInst);
    hotkeysRegistered_ = false;
    registerAllHotkeys(true);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    cleanup();
    return 0;
}

void App::cleanup() {
    closeSettingsDialog();
    overlay_ui::cleanup();
    if (hotkeysRegistered_ && hwnd_) {
        unregisterHotkey(hwnd_, ID_HOTKEY_CONVERT);
        unregisterHotkey(hwnd_, ID_HOTKEY_UNDO);
        hotkeysRegistered_ = false;
    }
    hook_.uninstall();
    if (hwnd_) {
        KillTimer(hwnd_, kTimerDeferred);
        KillTimer(hwnd_, kTimerHookWatchdog);
        tray_ui::remove(hwnd_);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    deferred_ = DeferredBoundary{};
    buffer_.reset();
    undo_ = UndoSnapshot{};
}

LRESULT CALLBACK App::wndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* self = nullptr;
    if (msg == WM_NCCREATE) {
        CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<App*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->wndProc(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT App::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case tray_ui::WM_APP_TRAY: {
            UINT ev = LOWORD(lParam);
            if (ev == WM_LBUTTONUP || ev == WM_RBUTTONUP || ev == WM_MBUTTONUP ||
                ev == WM_XBUTTONUP || ev == WM_CONTEXTMENU || ev == NIN_SELECT ||
                ev == NIN_KEYSELECT) {
                int cmd = tray_ui::showMenu(hwnd);
                if (cmd) handleTrayCommand(cmd);
            }
            return 0;
        }
        case WM_HOTKEY: {
            if (wParam == ID_HOTKEY_CONVERT)
                handleManualConvert();
            else if (wParam == ID_HOTKEY_UNDO)
                handleUndo();
            return 0;
        }
        case WM_APP_KEY_EVENT:
            processHookEvents();
            return 0;
        case WM_TIMER:
            if (wParam == kTimerDeferred) {
                KillTimer(hwnd, kTimerDeferred);
                completeDeferredBoundary();
                return 0;
            }
            if (wParam == kTimerHookWatchdog) {
                maintainHook();
                return 0;
            }
            break;
        case WM_APP_SHOW_SETTINGS:
            showSettings();
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wParam) {
                closeSettingsDialog();
                PostQuitMessage(0);
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_NCDESTROY:
            if (hwnd == hwnd_) hwnd_ = nullptr;
            break;
        case WM_CLOSE:
            closeSettingsDialog();
            if (hotkeysRegistered_) {
                unregisterHotkey(hwnd, ID_HOTKEY_CONVERT);
                unregisterHotkey(hwnd, ID_HOTKEY_UNDO);
                hotkeysRegistered_ = false;
            }
            tray_ui::remove(hwnd);
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool App::isAllowedForeground(HWND fg) {
    if (testHooks_) return testHooks_->foregroundAllowed;
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) return false; // our own windows
    if (rules::isBlockedContext(fg)) return false;
    return true;
}

HWND App::foregroundWindow() const {
    if (testHooks_) return testHooks_->foreground;
    return GetForegroundWindow();
}

bool App::sendReplacement(size_t backspaces, const std::wstring& text,
                          wchar_t trailingChar, unsigned trailingVk,
                          bool releaseModifiers) {
    if (testHooks_) {
        if (!testHooks_->injectOk) return false;
        testHooks_->replacements.push_back(
            AppTestHooks::Injection{backspaces, text, trailingChar, trailingVk,
                                    releaseModifiers});
        return true;
    }
    return injector::sendReplacement(backspaces, text, trailingChar, trailingVk,
                                     releaseModifiers);
}

bool App::sendKey(unsigned vk) {
    if (testHooks_) {
        if (!testHooks_->injectOk) return false;
        testHooks_->keys.push_back(vk);
        return true;
    }
    return injector::sendKey(vk);
}

void App::switchLayout(HKL hkl) {
    if (testHooks_) {
        testHooks_->layoutSwitches.push_back(hkl);
        return;
    }
    layout_switcher::switchToHKL(hkl);
}

void App::playFeedback() {
    if (testHooks_) {
        ++testHooks_->sounds;
        return;
    }
    sound::play();
}

void App::playTypoFeedback() {
    if (testHooks_) {
        ++testHooks_->typoSounds;
        return;
    }
    sound::playTypo();
}

void App::notifyCorrection(ActionKind kind, const std::wstring& before,
                           const std::wstring& after, bool undoAction,
                           bool redoAction, bool skipped) {
    if (testHooks_) {
        AppTestHooks::OverlayEvent ev;
        ev.kind = kind;
        ev.original = before;
        ev.corrected = after;
        ev.undo = undoAction || redoAction;
        ev.skipped = skipped;
        testHooks_->overlays.push_back(std::move(ev));
        return;
    }
    if (!settings_.overlay) return;
    const std::wstring msg =
        formatCorrectionMessage(kind, before, after, undoAction, redoAction, skipped);
    if (!msg.empty()) overlay_ui::show(msg);
}

void App::armDeferredTimer() {
    if (testHooks_) {
        ++testHooks_->deferredTimers;
        return;
    }
    SetTimer(hwnd_, kTimerDeferred, kDeferredBoundaryDelayMs, nullptr);
}

App::ActionPlan App::decideAction(const std::wstring& word, HWND fg) {
    (void)fg;
    ActionPlan plan;
    if (word.empty() || !rules::isSafeForAutoSwitch(word)) return plan;

    HKL before = layout_switcher::currentForegroundHKL();
    plan.before = before;
    plan.after = before;

    if (settings_.enabled) {
        // E2 first: double capital at the start of a word.
        std::wstring fixed;
        if (rules::fixDoubleCapital(word, fixed)) {
            Lang lang = converter::hasCyrillic(fixed) ? Lang::Ru : Lang::En;
            if (detector::looksValid(fixed, lang)) {
                plan.act = true;
                plan.kind = ActionKind::DoubleCapital;
                plan.replacement = fixed;
                plan.layoutSwitch = false;
                plan.target = lang;
                return plan;
            }
        }

        // A1: layout detection.
        detector::Decision d = detector::detect(word, layout_switcher::langOf(before));
        if (d != detector::Decision::Keep) {
            bool cyr = converter::hasCyrillic(word);
            bool lat = converter::hasLatin(word);
            if (!(cyr && lat) &&
                (cyr || lat || hasConvertibleLayoutSymbol(word))) {
                Lang src = cyr ? Lang::Ru : Lang::En;
                Lang target = (d == detector::Decision::SwitchToRu) ? Lang::Ru : Lang::En;
                if (src != target) {
                    std::wstring repl = converter::convert(word, src, target);
                    if (repl != word) {
                        plan.act = true;
                        plan.kind = ActionKind::Layout;
                        plan.replacement = repl;
                        plan.layoutSwitch = true;
                        plan.target = target;
                        plan.after = layout_switcher::findLayoutFor(target);
                        return plan;
                    }
                }
            }
        }
    }

    // Russian typo correction, independent from layout auto-switching.
    if (settings_.fix_typos && typo::isRussianWordToken(word)) {
        typo::Correction c = typo::correctWord(word);
        if (c.changed) {
            plan.act = true;
            plan.kind = ActionKind::Typo;
            plan.replacement = c.replacement;
            plan.layoutSwitch = false;
            plan.target = Lang::Ru;
            return plan;
        }
    }
    return plan;
}

void App::processHookEvents() {
    // While a delayed boundary replacement is pending, leave the remaining
    // events queued so injections stay ordered; the timer resumes draining.
    if (deferred_.active) return;
    HookEvent ev;
    while (!deferred_.active && hook_.popEvent(ev)) {
        processHookEvent(ev);
    }
}

void App::invalidateUndo() {
    undo_ = UndoSnapshot{};
}

void App::onHookActivity(const HookActivity& a) {
    auto popLast = [](std::wstring& s) {
        if (s.empty()) return;
        const wchar_t last = s.back();
        s.pop_back();
        // Keep UTF-16 surrogate pairs together during backspace.
        if (!s.empty() && last >= 0xDC00 && last <= 0xDFFF) {
            const wchar_t prev = s.back();
            if (prev >= 0xD800 && prev <= 0xDBFF) s.pop_back();
        }
    };

    if (a.kind == HookActivity::Kind::Reset) {
        if (deferred_.active) {
            // Focus/caret changed while a boundary replacement was pending:
            // never inject into a different caret position.
            deferred_.cancelled = true;
            deferred_.typedAfter.clear();
        }
        invalidateUndo();
        return;
    }

    if (deferred_.active) {
        if (deferred_.cancelled) return;
        if (a.kind == HookActivity::Kind::Char) {
            if (deferred_.typedAfter.size() >= kMaxUndoTail) {
                deferred_.cancelled = true;
                deferred_.typedAfter.clear();
                invalidateUndo();
                return;
            }
            deferred_.typedAfter.push_back(a.ch);
        } else if (a.kind == HookActivity::Kind::Backspace) {
            if (!deferred_.typedAfter.empty()) {
                popLast(deferred_.typedAfter);
            } else {
                // The user deleted the boundary/text that triggered the
                // pending correction: cancel it instead of touching the caret.
                deferred_.cancelled = true;
                invalidateUndo();
            }
        }
        return;
    }

    if (!undo_.valid) return;
    if (a.kind == HookActivity::Kind::Char) {
        if (undo_.tail.size() >= kMaxUndoTail) {
            invalidateUndo();
            return;
        }
        undo_.tail.push_back(a.ch);
    } else if (a.kind == HookActivity::Kind::Backspace) {
        if (!undo_.tail.empty()) {
            popLast(undo_.tail);
        } else {
            // Backspace reached the replaced word/trailing separator itself,
            // so the saved snapshot no longer matches the editor text.
            invalidateUndo();
        }
    }
}

void App::processHookEvent(const HookEvent& ev) {
    if (ev.kind == HookEvent::Kind::Reset) {
        invalidateUndo();
        return;
    }
    if (ev.kind == HookEvent::Kind::UndoHotkey) {
        if (isCtrlPauseHotkey(settings_.hotkeyUndo)) handleUndo();
        return;
    }
    HWND fg = foregroundWindow();

    bool autoEnabled = settings_.enabled || settings_.fix_typos;
    bool allowed = autoEnabled && isAllowedForeground(fg) &&
                   rules::isSafeForAutoSwitch(ev.word);
    ActionPlan plan;
    if (allowed) plan = decideAction(ev.word, fg);

    if (ev.kind == HookEvent::Kind::ControlBoundary) {
        if (!plan.act) {
            // The key was swallowed by the hook, so re-inject the separator.
            sendKey(ev.separatorVk);
            invalidateUndo();
            if (allowed && settings_.fix_typos && typo::isRussianWordToken(ev.word)) {
                const std::wstring lower = lowerCopy(ev.word);
                if (!ru_dictionary::contains(lower)) {
                    notifyCorrection(ActionKind::Typo, ev.word, ev.word, false, false, true);
                }
            }
            return;
        }
        bool ok = sendReplacement(ev.word.size(), plan.replacement, 0,
                                  ev.separatorVk);
        if (!ok) {
            // Do not silently lose the swallowed Enter/Tab.
            sendKey(ev.separatorVk);
            invalidateUndo();
            return;
        }
        if (plan.layoutSwitch && plan.after)
            switchLayout(plan.after);
        invalidateUndo(); // caret moved to a new line/tab stop
        if (settings_.sound) {
            if (plan.kind == ActionKind::Typo)
                playTypoFeedback();
            else
                playFeedback();
        }
        notifyCorrection(plan.kind, ev.word, plan.replacement);
        return;
    }

    // PrintableBoundary: the separator was already delivered to the target
    // application. Give it a moment to process the key, then replace both the
    // word and the separator — without blocking the message loop, so hook
    // callbacks keep being serviced during the delay.
    if (!plan.act) {
        if (allowed && settings_.fix_typos && typo::isRussianWordToken(ev.word)) {
            const std::wstring lower = lowerCopy(ev.word);
            if (!ru_dictionary::contains(lower)) {
                notifyCorrection(ActionKind::Typo, ev.word, ev.word, false, false, true);
            }
        }
        // Ordinary typing/boundaries do not invalidate the last correction;
        // tail characters are recorded through onHookActivity().
        return;
    }
    invalidateUndo(); // a new correction will replace the previous snapshot
    deferred_ = DeferredBoundary{};
    deferred_.active = true;
    deferred_.ev = ev;
    deferred_.plan = std::move(plan);
    deferred_.foreground = fg;
    armDeferredTimer();
}

void App::completeDeferredBoundary() {
    if (!deferred_.active) return;
    DeferredBoundary d = std::move(deferred_);
    deferred_ = DeferredBoundary{};
    if (d.cancelled) {
        // The caret/text changed while waiting: leave user input untouched.
        processHookEvents();
        return;
    }
    HWND fg = d.foreground;

    HookEvent ev = std::move(d.ev);
    ActionPlan plan = std::move(d.plan);
    std::wstring tail = std::move(d.typedAfter);

    wchar_t outSep = ev.separatorChar;
    if (plan.layoutSwitch)
        outSep = converter::mapBoundaryChar(outSep,
                                            converter::opposite(plan.target),
                                            plan.target);
    bool ok = false;
    if (tail.empty()) {
        ok = sendReplacement(ev.word.size() + 1, plan.replacement, outSep, 0);
    } else {
        // Characters typed during the short deferred delay are already in the
        // editor after the separator; delete them too and re-insert them after
        // the corrected word so nothing is lost or shifted.
        std::wstring text = plan.replacement;
        if (outSep != 0) text.push_back(outSep);
        text += tail;
        ok = sendReplacement(ev.word.size() + 1 + tail.size(), text, 0, 0);
    }
    if (!ok) {
        invalidateUndo();
        processHookEvents();
        return;
    }
    if (plan.layoutSwitch && plan.after)
        switchLayout(plan.after);
    // Remember the text that is actually in the editor now. If the next token
    // was already completed during the delay, keep that newer last-word state.
    const bool nextTokenCommitted =
        !buffer_.lastWord().empty() && buffer_.lastWord() != ev.word;
    if (!nextTokenCommitted) {
        buffer_.setLastWord(plan.replacement);
        buffer_.setLastSeparator(outSep);
    }

    UndoSnapshot snap;
    snap.valid = true;
    snap.original = ev.word;
    snap.replaced = plan.replacement;
    snap.layoutBefore = plan.layoutSwitch ? plan.before : nullptr;
    snap.layoutAfter = plan.layoutSwitch ? plan.after : nullptr;
    snap.originalTrailing = ev.separatorChar;
    snap.replacedTrailing = outSep;
    snap.tail = tail;
    snap.foreground = fg;
    undo_ = std::move(snap);
    if (settings_.sound) {
        if (plan.kind == ActionKind::Typo)
            playTypoFeedback();
        else
            playFeedback();
    }
    notifyCorrection(plan.kind, ev.word, plan.replacement);
    processHookEvents();
}

void App::maintainHook() {
    if (!hwnd_) return;
    if (hook_.installed()) {
        hook_.reinstall();
    } else {
        hook_.install(hwnd_, WM_APP_KEY_EVENT, &buffer_,
                      [this](const HookActivity& a) { onHookActivity(a); });
    }
}

void App::handleManualConvert() {
    HWND fg = GetForegroundWindow();
    if (!isAllowedForeground(fg)) return;
    waitForHotkeyReleased(settings_.hotkeyConvert.vk);

    std::wstring word = buffer_.word();
    wchar_t trailing = 0;
    if (word.empty() && buffer_.hasLastWord()) {
        word = buffer_.lastWord();
        trailing = buffer_.lastSeparator();
    }
    if (!word.empty()) {
        // The word is still being typed (no boundary), but the user may have
        // selected it (for example, a selection method that did not reset the
        // buffer). If the selection matches the current token, convert it as a
        // selection first; otherwise a backspace-based replacement would eat
        // characters before the selection.
        if (handleManualConvertSelection(fg)) return;
        if (!rules::isSafeForManualSwitch(word)) return;
        bool cyr = converter::hasCyrillic(word);
        bool lat = converter::hasLatin(word);
        if (cyr && lat) return;
        if (!cyr && !lat && !hasConvertibleLayoutSymbol(word)) return;
        Lang from = cyr ? Lang::Ru : Lang::En;
        Lang to = converter::opposite(from);
        std::wstring repl = converter::convert(word, from, to);
        if (repl == word) return;

        HKL before = layout_switcher::currentForegroundHKL();
        HKL after = layout_switcher::findLayoutFor(to);
        wchar_t outTrailing = trailing;
        if (trailing != 0)
            outTrailing = converter::mapBoundaryChar(trailing, from, to);
        bool ok = injector::sendReplacement(word.size() + (trailing ? 1 : 0),
                                            repl, outTrailing, 0);
        if (!ok) return;
        buffer_.reset();
        layout_switcher::switchToLang(to);

        UndoSnapshot snap;
        snap.valid = true;
        snap.original = word;
        snap.replaced = repl;
        snap.layoutBefore = before;
        snap.layoutAfter = after;
        snap.originalTrailing = trailing;
        snap.replacedTrailing = outTrailing;
        snap.foreground = fg;
        undo_ = snap;
        if (settings_.sound) sound::play();
        notifyCorrection(ActionKind::None, word, repl);
        return;
    }

    handleManualConvertSelection(fg);
}

bool App::handleManualConvertSelection(HWND fg) {
    (void)fg;
    SavedClipboard saved;
    if (!clipboard_safe::saveClipboard(saved)) return false;

    DWORD seqBefore = GetClipboardSequenceNumber();
    bool sentC = injector::sendCtrlKey('C', true);
    if (!sentC) {
        clipboard_safe::restoreClipboard(saved);
        return false;
    }

    bool changed = false;
    // Give slower applications more time to place the selection on the
    // clipboard (up to ~800 ms).
    for (int i = 0; i < 80; ++i) {
        Sleep(10);
        if (GetClipboardSequenceNumber() != seqBefore) {
            changed = true;
            break;
        }
    }
    if (!changed) {
        clipboard_safe::restoreClipboard(saved);
        return false;
    }

    bool converted = false;
    std::wstring text;
    if (clipboard_safe::readClipboardText(text) && !text.empty()) {
        // For an explicit selection the user asks for a forced layout change:
        // convert any selected text regardless of dictionary/safety rules and
        // regardless of mixed scripts or digits/punctuation.
        bool cyr = converter::hasCyrillic(text);
        bool lat = converter::hasLatin(text);
        Lang from = Lang::En;
        Lang to = Lang::Ru;
        std::wstring conv;
        if (cyr && !lat) {
            from = Lang::Ru;
            to = Lang::En;
            conv = converter::convert(text, from, to);
        } else if (lat && !cyr) {
            from = Lang::En;
            to = Lang::Ru;
            conv = converter::convert(text, from, to);
        } else if (cyr && lat) {
            // Mixed text: flip every letter to the opposite layout.
            HKL cur = layout_switcher::currentForegroundHKL();
            from = layout_switcher::langOf(cur);
            to = converter::opposite(from);
            conv.reserve(text.size());
            for (wchar_t c : text) {
                if (c >= 0x0400 && c <= 0x04FF)
                    conv.push_back(converter::mapChar(c, Lang::Ru, Lang::En));
                else if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z'))
                    conv.push_back(converter::mapChar(c, Lang::En, Lang::Ru));
                else
                    conv.push_back(converter::mapChar(c, from, to));
            }
        } else {
            HKL cur = layout_switcher::currentForegroundHKL();
            from = layout_switcher::langOf(cur);
            to = converter::opposite(from);
            conv = converter::convert(text, from, to);
        }
        if (conv != text && clipboard_safe::setClipboardText(conv)) {
            if (injector::sendCtrlKey('V', true)) {
                Sleep(350);
                layout_switcher::switchToLang(to);
                invalidateUndo();
                if (settings_.sound) sound::play();
                notifyCorrection(ActionKind::None, text, conv);
                converted = true;
            }
        }
    }
    Sleep(10);
    clipboard_safe::restoreClipboard(saved);
    return converted;
}

void App::handleUndo() {
    if (!undo_.valid) return;
    HWND fg = foregroundWindow();
    if (fg != undo_.foreground) {
        invalidateUndo();
        return;
    }
    UndoSnapshot& snap = undo_;
    std::wstring overlayBefore;
    std::wstring overlayAfter;
    bool didUndo = false;
    bool didRedo = false;
    if (!snap.undone) {
        // First press: restore the original text/layout/separator while
        // preserving any text typed after the correction. Held modifiers are
        // released inside the same input batch, so Ctrl does not need to be
        // physically released before undo starts.
        const size_t shown = snap.replaced.size() +
                             (snap.replacedTrailing != 0 ? 1 : 0) +
                             snap.tail.size();
        std::wstring text = snap.original;
        if (snap.originalTrailing != 0) text.push_back(snap.originalTrailing);
        text += snap.tail;
        if (!sendReplacement(shown, text, 0, 0, true))
            return;
        if (snap.layoutBefore) switchLayout(snap.layoutBefore);
        snap.undone = true;
        overlayBefore = snap.replaced;
        overlayAfter = snap.original;
        didUndo = true;
    } else {
        // Second press: redo the conversion, again preserving typed tail text.
        const size_t shown = snap.original.size() +
                             (snap.originalTrailing != 0 ? 1 : 0) +
                             snap.tail.size();
        std::wstring text = snap.replaced;
        if (snap.replacedTrailing != 0) text.push_back(snap.replacedTrailing);
        text += snap.tail;
        if (!sendReplacement(shown, text, 0, 0, true))
            return;
        if (snap.layoutAfter) switchLayout(snap.layoutAfter);
        else if (snap.layoutBefore) switchLayout(snap.layoutBefore);
        snap.undone = false;
        overlayBefore = snap.original;
        overlayAfter = snap.replaced;
        didRedo = true;
    }
    // The editor text changed behind the buffer's back; forget the stale last
    // word so manual conversion cannot act on text that is no longer there.
    buffer_.reset();
    if (settings_.sound) playFeedback();
    notifyCorrection(ActionKind::None, overlayBefore, overlayAfter, didUndo, didRedo, false);
}

void App::handleTrayCommand(int cmd) {
    switch (cmd) {
        case tray_ui::IDM_SETTINGS:
            showSettings();
            break;
        case tray_ui::IDM_EXIT:
            PostQuitMessage(0);
            break;
        default:
            break;
    }
}

void App::registerAllHotkeys(bool warn) {
    if (!hwnd_) return;
    unregisterHotkey(hwnd_, ID_HOTKEY_CONVERT);
    unregisterHotkey(hwnd_, ID_HOTKEY_UNDO);
    hotkeyConvertOk_ = registerHotkey(hwnd_, ID_HOTKEY_CONVERT, settings_.hotkeyConvert);
    hotkeyUndoOk_ = registerHotkey(hwnd_, ID_HOTKEY_UNDO, settings_.hotkeyUndo);
    hotkeysRegistered_ = true;
    if (warn && (!hotkeyConvertOk_ || !hotkeyUndoOk_)) {
        MessageBoxW(nullptr,
                    L"Не удалось зарегистрировать одну из горячих клавиш: возможно, "
                    L"она уже занята другой программой. Её можно изменить в настройках.",
                    L"Keyswitch", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
    }
}

void App::showSettings() {
    if (settingsOpen_) return;
    settingsOpen_ = true;
    // Release global hotkeys while the dialog is open so the user can capture
    // any combination (including the currently assigned ones).
    if (hotkeysRegistered_ && hwnd_) {
        unregisterHotkey(hwnd_, ID_HOTKEY_CONVERT);
        unregisterHotkey(hwnd_, ID_HOTKEY_UNDO);
        hotkeysRegistered_ = false;
    }
    showSettingsDialog(hInst_, hwnd_, settings_,
                       [this](const Settings& s) { applySettings(s); });
    if (!hotkeysRegistered_) registerAllHotkeys(true);
    settingsOpen_ = false;
}

void App::applySettings(const Settings& next) {
    Settings s = next;
    if (s.autostart != isAutostartEnabled()) {
        setAutostart(s.autostart);
    }
    s.autostart = isAutostartEnabled();

    bool hotkeysChanged = (s.hotkeyConvert != settings_.hotkeyConvert) ||
                          (s.hotkeyUndo != settings_.hotkeyUndo) ||
                          !hotkeysRegistered_;
    settings_ = s;
    if (!settings_.fix_typos) {
        if (deferred_.active && deferred_.plan.kind == ActionKind::Typo) {
            deferred_ = DeferredBoundary{};
            if (hwnd_) KillTimer(hwnd_, kTimerDeferred);
        }
    }
    hook_.setEnabled(true); // manual conversion/undo also rely on the hook
    if (!settings_.enabled && !settings_.fix_typos) buffer_.reset();
    if (!settingsOpen_ && hotkeysChanged) registerAllHotkeys(false);
    if (!saveSettingsFile(settingsFilePath(), settings_) && !saveWarned_) {
        saveWarned_ = true;
        MessageBoxW(nullptr,
                    L"Не удалось сохранить Keyswitch.ini рядом с программой. "
                    L"Настройки будут действовать до выхода.",
                    L"Keyswitch", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
    }
}
