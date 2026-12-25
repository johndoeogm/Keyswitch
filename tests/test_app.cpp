#include "test_util.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <fstream>
#include <iterator>
#include <string>

#include "app.h"
#include "ru_dictionary.h"

struct AppTestAccess {
    static void setSettings(App& app, const Settings& s) { app.settings_ = s; }
    static void setHooks(App& app, AppTestHooks* hooks) { app.testHooks_ = hooks; }
    static App::ActionPlan decide(App& app, const std::wstring& word, HWND fg) {
        return app.decideAction(word, fg);
    }
    static void processEvent(App& app, const HookEvent& ev) {
        app.processHookEvent(ev);
    }
    static void completeDeferred(App& app) { app.completeDeferredBoundary(); }
    static bool deferredActive(const App& app) { return app.deferred_.active; }
    static ActionKind deferredKind(const App& app) { return app.deferred_.plan.kind; }
    static const std::wstring& deferredReplacement(const App& app) {
        return app.deferred_.plan.replacement;
    }
    static bool deferredLayoutSwitch(const App& app) {
        return app.deferred_.plan.layoutSwitch;
    }
    static void setUndoValid(App& app, bool valid) { app.undo_.valid = valid; }
    static const UndoSnapshot& undo(const App& app) { return app.undo_; }
    static const InputBuffer& buffer(const App& app) { return app.buffer_; }
    static void handleUndo(App& app) { app.handleUndo(); }
    static void activity(App& app, const HookActivity& a) {
        app.onHookActivity(a);
    }
};

namespace {

void ensureDictionaryLoaded() {
    if (ru_dictionary::isLoaded()) return;
    const std::string path = std::string(KS_SOURCE_DIR) + "/res/ru_words.txt";
    std::ifstream ifs(path, std::ios::binary);
    std::string data((std::istreambuf_iterator<char>(ifs)),
                     std::istreambuf_iterator<char>());
    CHECK(ru_dictionary::loadFromUtf8(data.data(), data.size()));
    CHECK(ru_dictionary::isLoaded());
}

HWND fakeForeground() {
    return reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x1234));
}

HookEvent printableBoundary(const wchar_t* word, wchar_t sep) {
    HookEvent ev;
    ev.kind = HookEvent::Kind::PrintableBoundary;
    ev.word = word;
    ev.separatorChar = sep;
    return ev;
}

HookEvent controlBoundary(const wchar_t* word, unsigned vk) {
    HookEvent ev;
    ev.kind = HookEvent::Kind::ControlBoundary;
    ev.word = word;
    ev.separatorVk = vk;
    return ev;
}

void typeChar(App& app, wchar_t ch) {
    HookActivity a;
    a.kind = HookActivity::Kind::Char;
    a.ch = ch;
    AppTestAccess::activity(app, a);
}

void pressBackspace(App& app) {
    HookActivity a;
    a.kind = HookActivity::Kind::Backspace;
    AppTestAccess::activity(app, a);
}

HookEvent resetEvent() {
    HookEvent ev;
    ev.kind = HookEvent::Kind::Reset;
    return ev;
}

} // namespace

TEST(decide_action_normal_typo_correction) {
    ensureDictionaryLoaded();
    App app;
    Settings s;
    s.enabled = true;
    s.fix_typos = true;
    AppTestAccess::setSettings(app, s);

    struct Case {
        const wchar_t* input;
        const wchar_t* expected;
    };
    const Case cases[] = {
        {L"функицю", L"функцию"},
        {L"первйо", L"первой"},
        {L"вслеенной", L"вселенной"},
        {L"испарвляет", L"исправляет"},
        {L"Функицю", L"Функцию"},
        {L"ФУНКИЦЮ", L"ФУНКЦИЮ"},
    };
    for (const Case& c : cases) {
        App::ActionPlan p = AppTestAccess::decide(app, c.input, nullptr);
        CHECK(p.act);
        CHECK(p.kind == ActionKind::Typo);
        CHECK_EQ_STR(p.replacement, c.expected);
        CHECK(p.replacement.size() == std::wstring(c.input).size());
        CHECK(!p.layoutSwitch);
        CHECK(p.before == p.after);
    }

    // Only the same-length transposition and doubled-consonant insertion are
    // allowed; other insertions and deletions are never performed.
    CHECK(!AppTestAccess::decide(app, L"пуш", nullptr).act);
    CHECK(!AppTestAccess::decide(app, L"нуовую", nullptr).act);
    CHECK(!AppTestAccess::decide(app, L"чререз", nullptr).act);
    CHECK(!AppTestAccess::decide(app, L"кинотеат", nullptr).act);
    App::ActionPlan doubled = AppTestAccess::decide(app, L"смешаный", nullptr);
    CHECK(doubled.act);
    CHECK(doubled.kind == ActionKind::Typo);
    CHECK_EQ_STR(doubled.replacement, L"смешанный");
    CHECK(doubled.replacement.size() == std::wstring(L"смешаный").size() + 1);

    // Forbidden substitutions stay untouched.
    CHECK(!AppTestAccess::decide(app, L"карова", nullptr).act);
    CHECK(!AppTestAccess::decide(app, L"превет", nullptr).act);

    // Already valid Russian words are untouched.
    CHECK(!AppTestAccess::decide(app, L"новую", nullptr).act);
    CHECK(!AppTestAccess::decide(app, L"через", nullptr).act);
    CHECK(!AppTestAccess::decide(app, L"исправляется", nullptr).act);
    CHECK(!AppTestAccess::decide(app, L"справляется", nullptr).act);

    // Non-Russian tokens are ignored by the typo step.
    CHECK(!AppTestAccess::decide(app, L"ghbdtn", nullptr).act ||
          AppTestAccess::decide(app, L"ghbdtn", nullptr).kind != ActionKind::Typo);
    CHECK(!AppTestAccess::decide(app, L"test1", nullptr).act);
}

TEST(decide_action_typo_independent_from_enabled) {
    ensureDictionaryLoaded();
    App app;

    // Layout disabled, typos enabled: typo step still works, layout step does not.
    Settings s;
    s.enabled = false;
    s.fix_typos = true;
    AppTestAccess::setSettings(app, s);
    App::ActionPlan p = AppTestAccess::decide(app, L"функицю", nullptr);
    CHECK(p.act);
    CHECK(p.kind == ActionKind::Typo);
    CHECK_EQ_STR(p.replacement, L"функцию");
    CHECK(!AppTestAccess::decide(app, L"ghbdtn", nullptr).act);

    // Layout enabled, typos disabled: typo step is skipped.
    s.enabled = true;
    s.fix_typos = false;
    AppTestAccess::setSettings(app, s);
    CHECK(!AppTestAccess::decide(app, L"функицю", nullptr).act);
    App::ActionPlan layout = AppTestAccess::decide(app, L"ghbdtn", nullptr);
    CHECK(layout.act);
    CHECK(layout.kind == ActionKind::Layout);
    CHECK(layout.layoutSwitch);
    CHECK_EQ_STR(layout.replacement, L"привет");

    // Both disabled: nothing automatic happens.
    s.enabled = false;
    s.fix_typos = false;
    AppTestAccess::setSettings(app, s);
    CHECK(!AppTestAccess::decide(app, L"нуовую", nullptr).act);
    CHECK(!AppTestAccess::decide(app, L"ghbdtn", nullptr).act);
}

TEST(decide_action_priority_double_capital_and_same_length_typos) {
    ensureDictionaryLoaded();
    App app;
    Settings s;
    s.enabled = true;
    s.fix_typos = true;
    AppTestAccess::setSettings(app, s);

    // Double-capital fix has priority over the typo step.
    App::ActionPlan dc = AppTestAccess::decide(app, L"ПРивет", nullptr);
    CHECK(dc.act);
    CHECK(dc.kind == ActionKind::DoubleCapital);
    CHECK_EQ_STR(dc.replacement, L"Привет");
    CHECK(!dc.layoutSwitch);

    // With layout auto-fix disabled, double-capital correction is skipped too.
    s.enabled = false;
    s.fix_typos = true;
    AppTestAccess::setSettings(app, s);
    CHECK(!AppTestAccess::decide(app, L"ПРивет", nullptr).act);

    // Same-length transposition typo corrections are planned normally.
    s.enabled = true;
    s.fix_typos = true;
    AppTestAccess::setSettings(app, s);
    App::ActionPlan same = AppTestAccess::decide(app, L"функицю", nullptr);
    CHECK(same.act);
    CHECK(same.kind == ActionKind::Typo);
    CHECK_EQ_STR(same.replacement, L"функцию");
    CHECK(same.replacement.size() == std::wstring(L"функицю").size());

    // Length-changing candidates other than doubled consonants are not planned.
    App::ActionPlan missing = AppTestAccess::decide(app, L"кинотеат", nullptr);
    CHECK(!missing.act);
    App::ActionPlan extra = AppTestAccess::decide(app, L"нуовую", nullptr);
    CHECK(!extra.act);
    App::ActionPlan doubleConsonant =
        AppTestAccess::decide(app, L"смешаный", nullptr);
    CHECK(doubleConsonant.act);
    CHECK(doubleConsonant.kind == ActionKind::Typo);
    CHECK_EQ_STR(doubleConsonant.replacement, L"смешанный");
}

TEST(boundary_typo_printable_deferred_and_completed) {
    ensureDictionaryLoaded();
    App app;
    AppTestHooks hooks;
    const HWND fg = fakeForeground();
    hooks.foreground = fg;
    Settings s;
    s.enabled = true;
    s.fix_typos = true;
    s.sound = true;
    AppTestAccess::setSettings(app, s);
    AppTestAccess::setHooks(app, &hooks);

    const HookEvent ev = printableBoundary(L"функицю", L' ');
    AppTestAccess::processEvent(app, ev);

    CHECK(AppTestAccess::deferredActive(app));
    CHECK(AppTestAccess::deferredKind(app) == ActionKind::Typo);
    CHECK_EQ_STR(AppTestAccess::deferredReplacement(app), L"функцию");
    CHECK(!AppTestAccess::deferredLayoutSwitch(app));
    CHECK(hooks.deferredTimers == 1);
    CHECK(hooks.replacements.empty());
    CHECK(hooks.layoutSwitches.empty());
    CHECK(hooks.sounds == 0);
    CHECK(!AppTestAccess::undo(app).valid);

    AppTestAccess::completeDeferred(app);
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.replacements.size() == 1);
    if (hooks.replacements.size() == 1) {
        const AppTestHooks::Injection& inj = hooks.replacements[0];
        CHECK(inj.backspaces == ev.word.size() + 1);
        CHECK_EQ_STR(inj.text, L"функцию");
        CHECK(inj.trailingChar == L' ');
        CHECK(inj.trailingVk == 0);
        CHECK(!inj.releaseModifiers);
    }
    CHECK(hooks.layoutSwitches.empty());
    CHECK(hooks.keys.empty());
    CHECK(hooks.typoSounds == 1);
    CHECK(hooks.sounds == 0);
    CHECK(AppTestAccess::buffer(app).word().empty());
    CHECK_EQ_STR(AppTestAccess::buffer(app).lastWord(), L"функцию");
    CHECK(AppTestAccess::buffer(app).lastSeparator() == L' ');

    const UndoSnapshot& u = AppTestAccess::undo(app);
    CHECK(u.valid);
    CHECK(!u.undone);
    CHECK_EQ_STR(u.original, L"функицю");
    CHECK_EQ_STR(u.replaced, L"функцию");
    CHECK(u.layoutAfter == nullptr);
    CHECK(u.originalTrailing == L' ');
    CHECK(u.replacedTrailing == L' ');
    CHECK(u.foreground == fg);
}

TEST(boundary_typo_works_when_layout_auto_disabled) {
    ensureDictionaryLoaded();
    App app;
    AppTestHooks hooks;
    hooks.foreground = fakeForeground();
    Settings s;
    s.enabled = false;
    s.fix_typos = true;
    AppTestAccess::setSettings(app, s);
    AppTestAccess::setHooks(app, &hooks);

    const HookEvent ev = printableBoundary(L"функицю", L' ');
    AppTestAccess::processEvent(app, ev);
    CHECK(AppTestAccess::deferredActive(app));
    CHECK(AppTestAccess::deferredKind(app) == ActionKind::Typo);
    CHECK_EQ_STR(AppTestAccess::deferredReplacement(app), L"функцию");
    CHECK(!AppTestAccess::deferredLayoutSwitch(app));
    CHECK(hooks.deferredTimers == 1);

    AppTestAccess::completeDeferred(app);
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.replacements.size() == 1);
    if (hooks.replacements.size() == 1) {
        const AppTestHooks::Injection& inj = hooks.replacements[0];
        CHECK(inj.backspaces == ev.word.size() + 1);
        CHECK_EQ_STR(inj.text, L"функцию");
        CHECK(inj.trailingChar == L' ');
        CHECK(inj.trailingVk == 0);
    }
    CHECK(hooks.layoutSwitches.empty());
    CHECK(hooks.typoSounds == 1);
    CHECK(hooks.sounds == 0);

    const UndoSnapshot& u = AppTestAccess::undo(app);
    CHECK(u.valid);
    CHECK(!u.undone);
    CHECK_EQ_STR(u.original, L"функицю");
    CHECK_EQ_STR(u.replaced, L"функцию");
    CHECK(u.layoutAfter == nullptr);
    CHECK(u.originalTrailing == L' ');
    CHECK(u.replacedTrailing == L' ');
}

TEST(boundary_typo_control_and_disabled_behavior) {
    ensureDictionaryLoaded();

    // Control boundary: typo correction works with layout auto-switch off and
    // re-injects the swallowed separator key after the replacement.
    {
        App app;
        AppTestHooks hooks;
        hooks.foreground = fakeForeground();
        Settings s;
        s.enabled = false;
        s.fix_typos = true;
        AppTestAccess::setSettings(app, s);
        AppTestAccess::setHooks(app, &hooks);

        const HookEvent ev = controlBoundary(L"функицю", VK_RETURN);
        AppTestAccess::processEvent(app, ev);
        CHECK(!AppTestAccess::deferredActive(app));
        CHECK(hooks.deferredTimers == 0);
        CHECK(hooks.replacements.size() == 1);
        if (hooks.replacements.size() == 1) {
            const AppTestHooks::Injection& inj = hooks.replacements[0];
            CHECK(inj.backspaces == ev.word.size());
            CHECK_EQ_STR(inj.text, L"функцию");
            CHECK(inj.trailingChar == 0);
            CHECK(inj.trailingVk == VK_RETURN);
            CHECK(!inj.releaseModifiers);
        }
        CHECK(hooks.keys.empty());
        CHECK(hooks.layoutSwitches.empty());
        CHECK(hooks.typoSounds == 1);
        CHECK(hooks.sounds == 0);
        CHECK(!AppTestAccess::undo(app).valid);
    }

    // Both automatic modes disabled: no plan, no deferred replacement; the
    // swallowed control key is re-injected and invalidates undo, while an
    // ordinary printable boundary keeps the previous undo snapshot.
    {
        App app;
        AppTestHooks hooks;
        hooks.foreground = fakeForeground();
        Settings s;
        s.enabled = false;
        s.fix_typos = false;
        AppTestAccess::setSettings(app, s);
        AppTestAccess::setHooks(app, &hooks);

        AppTestAccess::setUndoValid(app, true);
        AppTestAccess::processEvent(app, printableBoundary(L"функицю", L' '));
        CHECK(!AppTestAccess::deferredActive(app));
        CHECK(hooks.deferredTimers == 0);
        CHECK(hooks.replacements.empty());
        CHECK(hooks.keys.empty());
        CHECK(AppTestAccess::undo(app).valid);

        AppTestAccess::setUndoValid(app, true);
        AppTestAccess::processEvent(app, controlBoundary(L"функицю", VK_TAB));
        CHECK(!AppTestAccess::deferredActive(app));
        CHECK(hooks.replacements.empty());
        CHECK(hooks.keys.size() == 1);
        if (hooks.keys.size() == 1) CHECK(hooks.keys[0] == VK_TAB);
        CHECK(!AppTestAccess::undo(app).valid);
    }

    // Layout auto-switch enabled, typos disabled: typo-only candidate is
    // ignored at the boundary.
    {
        App app;
        AppTestHooks hooks;
        hooks.foreground = fakeForeground();
        Settings s;
        s.enabled = true;
        s.fix_typos = false;
        AppTestAccess::setSettings(app, s);
        AppTestAccess::setHooks(app, &hooks);

        AppTestAccess::processEvent(app, printableBoundary(L"функицю", L' '));
        CHECK(!AppTestAccess::deferredActive(app));
        CHECK(hooks.deferredTimers == 0);
        CHECK(hooks.replacements.empty());
        CHECK(hooks.keys.empty());
    }
}

TEST(boundary_layout_action_switches_layout_and_records_undo) {
    ensureDictionaryLoaded();
    App app;
    AppTestHooks hooks;
    hooks.foreground = fakeForeground();
    Settings s;
    s.enabled = true;
    s.fix_typos = true;
    AppTestAccess::setSettings(app, s);
    AppTestAccess::setHooks(app, &hooks);

    const HookEvent ev = printableBoundary(L"ghbdtn", L'.');
    AppTestAccess::processEvent(app, ev);
    CHECK(AppTestAccess::deferredActive(app));
    CHECK(AppTestAccess::deferredKind(app) == ActionKind::Layout);
    CHECK_EQ_STR(AppTestAccess::deferredReplacement(app), L"привет");
    CHECK(AppTestAccess::deferredLayoutSwitch(app));
    CHECK(hooks.deferredTimers == 1);

    AppTestAccess::completeDeferred(app);
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.replacements.size() == 1);
    if (hooks.replacements.size() == 1) {
        const AppTestHooks::Injection& inj = hooks.replacements[0];
        CHECK(inj.backspaces == ev.word.size() + 1);
        CHECK_EQ_STR(inj.text, L"привет");
        CHECK(inj.trailingChar == L'.');
        CHECK(inj.trailingVk == 0);
    }
    CHECK(hooks.layoutSwitches.size() == 1);
    CHECK(hooks.sounds == 1);
    CHECK(hooks.typoSounds == 0);

    const UndoSnapshot& u = AppTestAccess::undo(app);
    CHECK(u.valid);
    CHECK(!u.undone);
    CHECK_EQ_STR(u.original, L"ghbdtn");
    CHECK_EQ_STR(u.replaced, L"привет");
    CHECK(u.layoutAfter != nullptr);
    if (hooks.layoutSwitches.size() == 1)
        CHECK(u.layoutAfter == hooks.layoutSwitches[0]);
    CHECK(u.originalTrailing == L'.');
    CHECK(u.replacedTrailing == L'.');
}

TEST(typo_same_length_regressions) {
    ensureDictionaryLoaded();
    App app;
    AppTestHooks hooks;
    const HWND fg = fakeForeground();
    hooks.foreground = fg;
    Settings s;
    s.enabled = true;
    s.fix_typos = true;
    s.sound = true;
    AppTestAccess::setSettings(app, s);
    AppTestAccess::setHooks(app, &hooks);

    // "пуш" must not become "пунш": inserting a letter is forbidden. It also
    // has same-length forbidden substitutions ("душ", "куш"), so it is silent.
    AppTestAccess::processEvent(app, printableBoundary(L"пуш", L' '));
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.replacements.empty());
    CHECK(hooks.skipSounds == 0);
    CHECK(hooks.typoSounds == 0);

    // A missing final letter is not inserted; the uncorrectable word plays
    // the skip sound and stays untouched.
    AppTestAccess::processEvent(app, printableBoundary(L"кинотеат", L' '));
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.replacements.empty());
    CHECK(hooks.skipSounds == 1);
    CHECK(hooks.typoSounds == 0);

    // "испарвляет" transposes to the dictionary word "исправляет".
    AppTestAccess::processEvent(app, printableBoundary(L"испарвляет", L' '));
    CHECK(AppTestAccess::deferredActive(app));
    CHECK(AppTestAccess::deferredKind(app) == ActionKind::Typo);
    CHECK_EQ_STR(AppTestAccess::deferredReplacement(app), L"исправляет");
    AppTestAccess::completeDeferred(app);
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.replacements.size() == 1);
    if (hooks.replacements.size() == 1) {
        const AppTestHooks::Injection& inj = hooks.replacements[0];
        CHECK(inj.backspaces == std::wstring(L"испарвляет").size() + 1);
        CHECK_EQ_STR(inj.text, L"исправляет");
        CHECK(inj.text.size() == std::wstring(L"испарвляет").size());
        CHECK(inj.trailingChar == L' ');
    }
    CHECK(hooks.typoSounds == 1);
    CHECK(hooks.sounds == 0);

    // "исправляется" is a valid dictionary word and must not lose its "и"
    // (the old deletion behavior turned it into "справляется").
    App app2;
    AppTestHooks hooks2;
    hooks2.foreground = fg;
    AppTestAccess::setSettings(app2, s);
    AppTestAccess::setHooks(app2, &hooks2);
    AppTestAccess::processEvent(app2, printableBoundary(L"исправляется", L' '));
    CHECK(!AppTestAccess::deferredActive(app2));
    CHECK(hooks2.replacements.empty());
    CHECK(hooks2.typoSounds == 0);
    CHECK(hooks2.skipSounds == 0);
    CHECK(!AppTestAccess::undo(app2).valid);
}

TEST(typo_length_changing_words_untouched) {
    ensureDictionaryLoaded();
    App app;
    AppTestHooks hooks;
    hooks.foreground = fakeForeground();
    Settings s;
    s.enabled = true;
    s.fix_typos = true;
    AppTestAccess::setSettings(app, s);
    AppTestAccess::setHooks(app, &hooks);

    const wchar_t* words[] = {
        L"нуовую", L"чререз", L"приве", L"кинотеат",
    };
    for (const wchar_t* w : words) {
        AppTestAccess::processEvent(app, printableBoundary(w, L' '));
        CHECK(!AppTestAccess::deferredActive(app));
        CHECK(hooks.replacements.empty());
        CHECK(hooks.deferredTimers == 0);
        CHECK(!AppTestAccess::undo(app).valid);
    }
}

TEST(skip_sound_plays_when_typo_word_is_not_corrected) {
    ensureDictionaryLoaded();
    App app;
    AppTestHooks hooks;
    hooks.foreground = fakeForeground();
    Settings s;
    s.enabled = false;
    s.fix_typos = true;
    s.sound = true;
    AppTestAccess::setSettings(app, s);
    AppTestAccess::setHooks(app, &hooks);

    // Forbidden substitution ("карова", "превет") stays untouched and silent.
    AppTestAccess::processEvent(app, printableBoundary(L"карова", L' '));
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.replacements.empty());
    CHECK(hooks.skipSounds == 0);
    CHECK(hooks.typoSounds == 0);
    CHECK(hooks.sounds == 0);

    AppTestAccess::processEvent(app, printableBoundary(L"превет", L' '));
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.skipSounds == 0);

    // Correctly spelled dictionary words and non-Russian tokens stay silent.
    AppTestAccess::processEvent(app, printableBoundary(L"привет", L' '));
    AppTestAccess::processEvent(app, printableBoundary(L"ghbdtn", L' '));
    CHECK(hooks.skipSounds == 0);

    // Control boundary re-injects the separator and keeps substitution silent.
    AppTestAccess::processEvent(app, controlBoundary(L"карова", VK_RETURN));
    CHECK(hooks.keys.size() == 1);
    CHECK(hooks.skipSounds == 0);

    // An uncorrectable Russian token (missing final letter, no same-length
    // transposition) plays the skip sound and stays untouched.
    AppTestAccess::processEvent(app, printableBoundary(L"кинотеат", L' '));
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.skipSounds == 1);
    CHECK(hooks.typoSounds == 0);
    CHECK(hooks.replacements.empty());
}

TEST(undo_survives_typing_next_word_and_preserves_tail) {
    ensureDictionaryLoaded();
    App app;
    AppTestHooks hooks;
    const HWND fg = fakeForeground();
    hooks.foreground = fg;
    Settings s;
    s.enabled = false;
    s.fix_typos = true;
    s.sound = false;
    AppTestAccess::setSettings(app, s);
    AppTestAccess::setHooks(app, &hooks);

    // Correct "смешаный" -> "смешанный" via doubled-consonant insertion.
    AppTestAccess::processEvent(app, printableBoundary(L"смешаный", L' '));
    CHECK(AppTestAccess::deferredActive(app));
    CHECK(AppTestAccess::deferredKind(app) == ActionKind::Typo);
    CHECK_EQ_STR(AppTestAccess::deferredReplacement(app), L"смешанный");
    AppTestAccess::completeDeferred(app);
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.replacements.size() == 1);
    if (hooks.replacements.size() == 1) {
        const AppTestHooks::Injection& inj = hooks.replacements[0];
        CHECK(inj.backspaces == std::wstring(L"смешаный").size() + 1);
        CHECK_EQ_STR(inj.text, L"смешанный");
        CHECK(inj.trailingChar == L' ');
    }

    const UndoSnapshot& u = AppTestAccess::undo(app);
    CHECK(u.valid);
    CHECK(!u.undone);
    CHECK_EQ_STR(u.original, L"смешаный");
    CHECK_EQ_STR(u.replaced, L"смешанный");
    CHECK(u.tail.empty());

    // Type the next word and its boundary; the correction stays undoable and
    // the typed text is remembered as the tail.
    const std::wstring next = L"привет";
    for (wchar_t ch : next) typeChar(app, ch);
    typeChar(app, L' ');
    AppTestAccess::processEvent(app, printableBoundary(L"привет", L' '));
    CHECK(!AppTestAccess::deferredActive(app));
    CHECK(hooks.replacements.size() == 1);
    CHECK(AppTestAccess::undo(app).valid);
    CHECK_EQ_STR(AppTestAccess::undo(app).tail, L"привет ");

    // Undo replaces only the corrected word and keeps the next word intact.
    AppTestAccess::handleUndo(app);
    CHECK(hooks.replacements.size() == 2);
    if (hooks.replacements.size() == 2) {
        const AppTestHooks::Injection& inj = hooks.replacements[1];
        CHECK(inj.backspaces ==
              std::wstring(L"смешанный").size() + 1 + std::wstring(L"привет ").size());
        CHECK_EQ_STR(inj.text, L"смешаный привет ");
        CHECK(inj.trailingChar == 0);
        CHECK(inj.releaseModifiers);
    }
    CHECK(AppTestAccess::undo(app).undone);

    // Second press redoes the correction while preserving the same tail.
    AppTestAccess::handleUndo(app);
    CHECK(hooks.replacements.size() == 3);
    if (hooks.replacements.size() == 3) {
        const AppTestHooks::Injection& inj = hooks.replacements[2];
        CHECK(inj.backspaces ==
              std::wstring(L"смешаный").size() + 1 + std::wstring(L"привет ").size());
        CHECK_EQ_STR(inj.text, L"смешанный привет ");
        CHECK(inj.trailingChar == 0);
        CHECK(inj.releaseModifiers);
    }
    CHECK(!AppTestAccess::undo(app).undone);

    // Backspace only trims the typed tail; reaching the replaced word itself
    // invalidates the snapshot.
    typeChar(app, L'!');
    CHECK_EQ_STR(AppTestAccess::undo(app).tail, L"привет !");
    pressBackspace(app);
    CHECK_EQ_STR(AppTestAccess::undo(app).tail, L"привет ");
    for (size_t i = 0; i < std::wstring(L"привет ").size(); ++i)
        pressBackspace(app);
    CHECK(AppTestAccess::undo(app).valid);
    CHECK(AppTestAccess::undo(app).tail.empty());
    pressBackspace(app);
    CHECK(!AppTestAccess::undo(app).valid);
}

TEST(undo_retained_until_reset_or_new_correction) {
    ensureDictionaryLoaded();
    App app;
    AppTestHooks hooks;
    hooks.foreground = fakeForeground();
    Settings s;
    s.enabled = false;
    s.fix_typos = true;
    s.sound = false;
    AppTestAccess::setSettings(app, s);
    AppTestAccess::setHooks(app, &hooks);

    AppTestAccess::processEvent(app, printableBoundary(L"функицю", L' '));
    AppTestAccess::completeDeferred(app);
    CHECK(AppTestAccess::undo(app).valid);

    // Ordinary typing and a completed ordinary word keep undo valid.
    typeChar(app, L'д');
    typeChar(app, L'а');
    AppTestAccess::processEvent(app, printableBoundary(L"да", L' '));
    CHECK(AppTestAccess::undo(app).valid);

    // Reset/navigation/click invalidates.
    AppTestAccess::processEvent(app, resetEvent());
    CHECK(!AppTestAccess::undo(app).valid);

    // A new correction replaces the previous snapshot and starts an empty tail.
    AppTestAccess::processEvent(app, printableBoundary(L"функицю", L' '));
    AppTestAccess::completeDeferred(app);
    typeChar(app, L'x');
    CHECK(AppTestAccess::undo(app).valid);
    CHECK_EQ_STR(AppTestAccess::undo(app).tail, L"x");
    AppTestAccess::processEvent(app, printableBoundary(L"смешаный", L' '));
    AppTestAccess::completeDeferred(app);
    const UndoSnapshot& u = AppTestAccess::undo(app);
    CHECK(u.valid);
    CHECK_EQ_STR(u.original, L"смешаный");
    CHECK_EQ_STR(u.replaced, L"смешанный");
    CHECK(u.tail.empty());
}

TEST(skip_sound_respects_sound_and_fix_typos_settings) {
    ensureDictionaryLoaded();

    Settings muted;
    muted.enabled = false;
    muted.fix_typos = true;
    muted.sound = false;
    {
        App app;
        AppTestHooks hooks;
        hooks.foreground = fakeForeground();
        AppTestAccess::setSettings(app, muted);
        AppTestAccess::setHooks(app, &hooks);
        AppTestAccess::processEvent(app, printableBoundary(L"кинотеат", L' '));
        CHECK(hooks.skipSounds == 0);
        AppTestAccess::processEvent(app, controlBoundary(L"карова", VK_RETURN));
        CHECK(hooks.skipSounds == 0);
    }

    Settings typosOff;
    typosOff.enabled = true;
    typosOff.fix_typos = false;
    typosOff.sound = true;
    {
        App app;
        AppTestHooks hooks;
        hooks.foreground = fakeForeground();
        AppTestAccess::setSettings(app, typosOff);
        AppTestAccess::setHooks(app, &hooks);
        AppTestAccess::processEvent(app, printableBoundary(L"карова", L' '));
        CHECK(hooks.skipSounds == 0);
        AppTestAccess::processEvent(app, printableBoundary(L"функицю", L' '));
        CHECK(hooks.skipSounds == 0);
    }
}
