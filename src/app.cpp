#include "app.h"

#include <windows.h>

#include "autostart.h"
#include "clipboard_safe.h"
#include "converter.h"
#include "injector.h"
#include "layout_detector.h"
#include "layout_switcher.h"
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

bool hasFinalInsertionCandidate(const std::wstring& word) {
    if (!typo::isRussianWordToken(word)) return false;
    std::wstring lower = lowerCopy(word);
    if (ru_dictionary::contains(lower)) return false;
    static const wchar_t kLetters[] = L"абвгдеёжзийклмнопрстуфхцчшщъыьэюя";
    for (const wchar_t* p = kLetters; *p; ++p) {
        if (ru_dictionary::contains(lower + *p)) return true;
    }
    return false;
}
} // namespace

int App::run(HINSTANCE hInst) {
    hInst_ = hInst;
    sound::init(hInst);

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
                       [this]() { undo_.valid = false; })) {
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
    pendingInsertion_ = PendingFinalInsertion{};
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
            if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU || ev == WM_LBUTTONUP) {
                int cmd = tray_ui::showMenu(hwnd, settings_.enabled, settings_.fix_typos,
                                            isAutostartEnabled());
                if (cmd) handleTrayCommand(cmd);
            } else if (ev == WM_LBUTTONDBLCLK) {
                showSettings();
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

void App::playSkipFeedback() {
    if (testHooks_) {
        ++testHooks_->skipSounds;
        return;
    }
    sound::playSkip();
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
            plan.insertsAtEnd = c.insertsAtEnd;
            plan.target = Lang::Ru;
            return plan;
        }
        // A Russian token missing from the dictionary that could not be
        // corrected is skipped; the caller plays the short "не-а" signal,
        // except for words that would only match via a forbidden single-letter
        // substitution (such as "карова"/"превет"), which stay silent.
        if (!ru_dictionary::contains(lowerCopy(word)) &&
            !c.forbiddenSubstitution) {
            plan.typoSkipped = true;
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

void App::processHookEvent(const HookEvent& ev) {
    if (ev.kind == HookEvent::Kind::Reset) {
        pendingInsertion_ = PendingFinalInsertion{};
        undo_.valid = false;
        return;
    }
    if (ev.kind == HookEvent::Kind::UndoHotkey) {
        pendingInsertion_ = PendingFinalInsertion{};
        if (isCtrlPauseHotkey(settings_.hotkeyUndo)) handleUndo();
        return;
    }
    HWND fg = foregroundWindow();

    auto correctedSecondWord = [&](const std::wstring& w) -> std::wstring {
        if (!settings_.fix_typos || !typo::isRussianWordToken(w)) return w;
        typo::Correction c = typo::correctWord(w);
        return c.changed ? c.replacement : w;
    };

    // Resolves the first word of a pending final-letter insertion. Unambiguous
    // corrections come from the stored plan; if the word alone is ambiguous
    // (for example "первы" -> первые/первый/первым/первых), only the next
    // word's first letter may disambiguate it.
    auto correctedPendingFirst = [&](const PendingFinalInsertion& pending,
                                     const std::wstring& next) -> std::wstring {
        if (!pending.correctedWord.empty()) return pending.correctedWord;
        std::wstring lower = lowerCopy(pending.originalWord);
        std::wstring unique;
        int matches = 0;
        wchar_t nextFirst = next.empty() ? 0 : uc::toLower(next[0]);
        bool matchesNextFirst = false;
        wchar_t nextFirstLetter = 0;
        static const wchar_t kLetters[] = L"абвгдеёжзийклмнопрстуфхцчшщъыьэюя";
        for (const wchar_t* p = kLetters; *p; ++p) {
            std::wstring cand = lower + *p;
            if (!ru_dictionary::contains(cand)) continue;
            ++matches;
            unique = cand;
            if (nextFirst && *p == nextFirst) {
                matchesNextFirst = true;
                nextFirstLetter = *p;
            }
        }
        std::wstring chosen;
        if (matches == 1)
            chosen = unique;
        else if (matches > 1 && matchesNextFirst)
            chosen = lower + nextFirstLetter;
        if (chosen.empty()) return pending.originalWord;
        return applyWordCase(pending.originalWord, chosen);
    };

    if (ev.kind == HookEvent::Kind::ControlBoundary) {
        if (pendingInsertion_.active) {
            bool match = pendingInsertion_.foreground == fg &&
                         !ev.word.empty() &&
                         ev.previousWord == pendingInsertion_.originalWord &&
                         ev.previousSeparator == L' ';
            if (match) {
                PendingFinalInsertion pending = pendingInsertion_;
                std::wstring original =
                    pending.originalWord + L' ' + ev.word;
                std::wstring outPrev, outNext;
                std::wstring replaced;
                if (typo::correctSplitPair(pending.originalWord, L' ',
                                           ev.word, outPrev, outNext))
                    replaced = outPrev + L' ' + outNext;
                else
                    replaced = correctedPendingFirst(pending, ev.word) + L' ' +
                               correctedSecondWord(ev.word);
                pendingInsertion_ = PendingFinalInsertion{};
                if (replaced == original) {
                    sendKey(ev.separatorVk);
                    undo_.valid = false;
                    if (settings_.sound) playSkipFeedback();
                    return;
                }
                bool ok = sendReplacement(original.size(), replaced, 0,
                                          ev.separatorVk);
                if (!ok) {
                    sendKey(ev.separatorVk);
                    undo_.valid = false;
                    return;
                }
                undo_.valid = false; // caret moved to a new line/tab stop
                if (settings_.sound) playTypoFeedback();
                return;
            }
            pendingInsertion_ = PendingFinalInsertion{};
        }
    }

    if (ev.kind == HookEvent::Kind::PrintableBoundary) {
        if (pendingInsertion_.active) {
            bool match = pendingInsertion_.foreground == fg &&
                         ev.previousWord == pendingInsertion_.originalWord &&
                         ev.previousSeparator == L' ';
            if (!match) {
                pendingInsertion_ = PendingFinalInsertion{};
            } else if (ev.word.empty()) {
                // A second separator/punctuation after the pending word.
                PendingFinalInsertion pending = pendingInsertion_;
                pendingInsertion_ = PendingFinalInsertion{};
                std::wstring correctedFirst =
                    correctedPendingFirst(pending, std::wstring());
                if (correctedFirst == pending.originalWord) {
                    undo_.valid = false;
                    if (settings_.sound) playSkipFeedback();
                    return;
                }
                std::wstring original =
                    pending.originalWord + L' ' + ev.separatorChar;
                std::wstring replaced =
                    correctedFirst + L' ' + ev.separatorChar;
                deferred_ = DeferredBoundary{};
                deferred_.active = true;
                deferred_.foreground = fg;
                deferred_.plan.kind = ActionKind::Typo;
                deferred_.plan.replacement = replaced;
                deferred_.custom = true;
                deferred_.customBackspaces = original.size();
                deferred_.customText = replaced;
                deferred_.customTrailingChar = 0;
                deferred_.undoOriginal = original;
                deferred_.undoReplaced = replaced;
                deferred_.undoOriginalTrailing = 0;
                deferred_.undoReplacedTrailing = 0;
                deferred_.lastWordAfter = correctedFirst;
                deferred_.lastSeparatorAfter = ev.separatorChar;
                armDeferredTimer();
                return;
            } else {
                PendingFinalInsertion pending = pendingInsertion_;
                pendingInsertion_ = PendingFinalInsertion{};
                std::wstring original = pending.originalWord + L' ' + ev.word;
                std::wstring outPrev, outNext;
                std::wstring replaced;
                std::wstring lastWord;
                if (typo::correctSplitPair(pending.originalWord, L' ',
                                           ev.word, outPrev, outNext)) {
                    replaced = outPrev + L' ' + outNext;
                    lastWord = outNext;
                } else {
                    lastWord = correctedSecondWord(ev.word);
                    replaced = correctedPendingFirst(pending, ev.word) + L' ' +
                               lastWord;
                }
                if (replaced == original) {
                    undo_.valid = false;
                    if (settings_.sound) playSkipFeedback();
                    return;
                }
                deferred_ = DeferredBoundary{};
                deferred_.active = true;
                deferred_.foreground = fg;
                deferred_.plan.kind = ActionKind::Typo;
                deferred_.plan.replacement = replaced;
                deferred_.custom = true;
                deferred_.customBackspaces = original.size() + 1;
                deferred_.customText = replaced;
                deferred_.customTrailingChar = ev.separatorChar;
                deferred_.undoOriginal = original;
                deferred_.undoReplaced = replaced;
                deferred_.undoOriginalTrailing = ev.separatorChar;
                deferred_.undoReplacedTrailing = ev.separatorChar;
                deferred_.lastWordAfter = lastWord;
                deferred_.lastSeparatorAfter = ev.separatorChar;
                armDeferredTimer();
                return;
            }
        }
        if (ev.word.empty()) {
            undo_.valid = false;
            return;
        }
    }

    bool autoEnabled = settings_.enabled || settings_.fix_typos;
    bool allowed = autoEnabled && isAllowedForeground(fg) &&
                   rules::isSafeForAutoSwitch(ev.word);
    ActionPlan plan;
    if (allowed) plan = decideAction(ev.word, fg);

    if (ev.kind == HookEvent::Kind::ControlBoundary) {
        if (!plan.act) {
            // The key was swallowed by the hook, so re-inject the separator.
            sendKey(ev.separatorVk);
            undo_.valid = false;
            if (settings_.sound && plan.typoSkipped) playSkipFeedback();
            return;
        }
        bool ok = sendReplacement(ev.word.size(), plan.replacement, 0,
                                  ev.separatorVk);
        if (!ok) {
            // Do not silently lose the swallowed Enter/Tab.
            sendKey(ev.separatorVk);
            undo_.valid = false;
            return;
        }
        if (plan.layoutSwitch && plan.after)
            switchLayout(plan.after);
        undo_.valid = false; // caret moved to a new line/tab stop
        if (settings_.sound) {
            if (plan.kind == ActionKind::Typo)
                playTypoFeedback();
            else
                playFeedback();
        }
        return;
    }

    // PrintableBoundary: the separator was already delivered to the target
    // application. Give it a moment to process the key, then replace both the
    // word and the separator — without blocking the message loop, so hook
    // callbacks keep being serviced during the delay.
    if (!plan.act && settings_.fix_typos && ev.separatorChar == L' ' &&
        hasFinalInsertionCandidate(ev.word)) {
        // Ambiguous final letter ("первы" fits первые/первый/первым/первых):
        // do not guess yet, wait for the next word to resolve or drop it.
        pendingInsertion_.active = true;
        pendingInsertion_.originalWord = ev.word;
        pendingInsertion_.correctedWord.clear();
        pendingInsertion_.separator = L' ';
        pendingInsertion_.foreground = fg;
        undo_.valid = false;
        return;
    }
    if (!plan.act) {
        undo_.valid = false;
        if (settings_.sound && plan.typoSkipped) playSkipFeedback();
        return;
    }
    if (plan.kind == ActionKind::Typo && plan.insertsAtEnd &&
        ev.separatorChar == L' ') {
        // The missing letter may belong to the next word ("первы йраз").
        // Keep the correction pending until the next boundary resolves it.
        pendingInsertion_.active = true;
        pendingInsertion_.originalWord = ev.word;
        pendingInsertion_.correctedWord = plan.replacement;
        pendingInsertion_.separator = L' ';
        pendingInsertion_.foreground = fg;
        undo_.valid = false;
        return;
    }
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
    HWND fg = d.foreground;

    if (d.custom) {
        bool ok = sendReplacement(d.customBackspaces, d.customText,
                                  d.customTrailingChar, 0);
        if (!ok) {
            undo_.valid = false;
            processHookEvents();
            return;
        }
        buffer_.setLastWord(d.lastWordAfter);
        buffer_.setLastSeparator(d.lastSeparatorAfter);
        UndoSnapshot snap;
        snap.valid = true;
        snap.original = d.undoOriginal;
        snap.replaced = d.undoReplaced;
        snap.layoutBefore = nullptr;
        snap.layoutAfter = nullptr;
        snap.originalTrailing = d.undoOriginalTrailing;
        snap.replacedTrailing = d.undoReplacedTrailing;
        snap.foreground = fg;
        undo_ = snap;
        if (settings_.sound) playTypoFeedback();
        processHookEvents();
        return;
    }

    HookEvent ev = std::move(d.ev);
    ActionPlan plan = std::move(d.plan);

    wchar_t outSep = ev.separatorChar;
    if (plan.layoutSwitch)
        outSep = converter::mapBoundaryChar(outSep,
                                            converter::opposite(plan.target),
                                            plan.target);
    bool ok = sendReplacement(ev.word.size() + 1, plan.replacement, outSep, 0);
    if (!ok) {
        undo_.valid = false;
        processHookEvents();
        return;
    }
    if (plan.layoutSwitch && plan.after)
        switchLayout(plan.after);
    // Remember the text that is actually in the editor now.
    buffer_.setLastWord(plan.replacement);
    buffer_.setLastSeparator(outSep);

    UndoSnapshot snap;
    snap.valid = true;
    snap.original = ev.word;
    snap.replaced = plan.replacement;
    snap.layoutBefore = plan.layoutSwitch ? plan.before : nullptr;
    snap.layoutAfter = plan.layoutSwitch ? plan.after : nullptr;
    snap.originalTrailing = ev.separatorChar;
    snap.replacedTrailing = outSep;
    snap.foreground = fg;
    undo_ = snap;
    if (settings_.sound) {
        if (plan.kind == ActionKind::Typo)
            playTypoFeedback();
        else
            playFeedback();
    }
    processHookEvents();
}

void App::maintainHook() {
    if (!hwnd_) return;
    if (hook_.installed()) {
        hook_.reinstall();
    } else {
        hook_.install(hwnd_, WM_APP_KEY_EVENT, &buffer_,
                      [this]() { undo_.valid = false; });
    }
}

void App::handleManualConvert() {
    pendingInsertion_ = PendingFinalInsertion{};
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
                undo_.valid = false;
                if (settings_.sound) sound::play();
                converted = true;
            }
        }
    }
    Sleep(10);
    clipboard_safe::restoreClipboard(saved);
    return converted;
}

void App::handleUndo() {
    pendingInsertion_ = PendingFinalInsertion{};
    if (!undo_.valid) return;
    HWND fg = foregroundWindow();
    if (fg != undo_.foreground) {
        undo_.valid = false;
        return;
    }
    UndoSnapshot& snap = undo_;
    if (!snap.undone) {
        // First press: restore the original text/layout/separator. Held
        // modifiers are released inside the same input batch, so Ctrl does not
        // need to be physically released before undo starts.
        size_t shown = snap.replaced.size() + (snap.replacedTrailing != 0 ? 1 : 0);
        if (!sendReplacement(shown, snap.original,
                             snap.originalTrailing, 0, true))
            return;
        if (snap.layoutBefore) switchLayout(snap.layoutBefore);
        snap.undone = true;
    } else {
        // Second press: redo the conversion.
        size_t shown = snap.original.size() + (snap.originalTrailing != 0 ? 1 : 0);
        if (!sendReplacement(shown, snap.replaced,
                             snap.replacedTrailing, 0, true))
            return;
        if (snap.layoutAfter) switchLayout(snap.layoutAfter);
        else if (snap.layoutBefore) switchLayout(snap.layoutBefore);
        snap.undone = false;
    }
    // The editor text changed behind the buffer's back; forget the stale last
    // word so manual conversion cannot act on text that is no longer there.
    buffer_.reset();
    if (settings_.sound) playFeedback();
}

void App::handleTrayCommand(int cmd) {
    switch (cmd) {
        case tray_ui::IDM_TOGGLE_ENABLED: {
            Settings next = settings_;
            next.enabled = !settings_.enabled;
            applySettings(next);
            break;
        }
        case tray_ui::IDM_TOGGLE_FIX_TYPOS: {
            Settings next = settings_;
            next.fix_typos = !settings_.fix_typos;
            applySettings(next);
            break;
        }
        case tray_ui::IDM_SETTINGS:
            showSettings();
            break;
        case tray_ui::IDM_TOGGLE_AUTOSTART: {
            Settings next = settings_;
            next.autostart = !isAutostartEnabled();
            applySettings(next);
            break;
        }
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
        pendingInsertion_ = PendingFinalInsertion{};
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
