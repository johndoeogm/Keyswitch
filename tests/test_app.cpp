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
        {L"нуовую", L"новую"},
        {L"функицю", L"функцию"},
        {L"чререз", L"через"},
        {L"смешаный", L"смешанный"},
        {L"Нуовую", L"Новую"},
        {L"НУОВУЮ", L"НОВУЮ"},
    };
    for (const Case& c : cases) {
        App::ActionPlan p = AppTestAccess::decide(app, c.input, nullptr);
        CHECK(p.act);
        CHECK(p.kind == ActionKind::Typo);
        CHECK_EQ_STR(p.replacement, c.expected);
        CHECK(!p.layoutSwitch);
        CHECK(p.before == p.after);
    }

    // Forbidden substitutions stay untouched.
    CHECK(!AppTestAccess::decide(app, L"карова", nullptr).act);
    CHECK(!AppTestAccess::decide(app, L"превет", nullptr).act);

    // Already valid Russian words are untouched.
    CHECK(!AppTestAccess::decide(app, L"новую", nullptr).act);
    CHECK(!AppTestAccess::decide(app, L"через", nullptr).act);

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
    App::ActionPlan p = AppTestAccess::decide(app, L"нуовую", nullptr);
    CHECK(p.act);
    CHECK(p.kind == ActionKind::Typo);
    CHECK_EQ_STR(p.replacement, L"новую");
    CHECK(!AppTestAccess::decide(app, L"ghbdtn", nullptr).act);

    // Layout enabled, typos disabled: typo step is skipped.
    s.enabled = true;
    s.fix_typos = false;
    AppTestAccess::setSettings(app, s);
    CHECK(!AppTestAccess::decide(app, L"нуовую", nullptr).act);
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

TEST(decide_action_priority_double_capital_and_inserts_at_end) {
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

    // insertsAtEnd is exposed on the plan for the deferred final insertion.
    s.enabled = true;
    s.fix_typos = true;
    AppTestAccess::setSettings(app, s);
    App::ActionPlan endInsert = AppTestAccess::decide(app, L"кинотеат", nullptr);
    CHECK(endInsert.act);
    CHECK(endInsert.kind == ActionKind::Typo);
    CHECK_EQ_STR(endInsert.replacement, L"кинотеатр");
    CHECK(endInsert.insertsAtEnd);

    App::ActionPlan middleInsert = AppTestAccess::decide(app, L"смешаный", nullptr);
    CHECK(middleInsert.act);
    CHECK(middleInsert.kind == ActionKind::Typo);
    CHECK_EQ_STR(middleInsert.replacement, L"смешанный");
    CHECK(!middleInsert.insertsAtEnd);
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

    const HookEvent ev = printableBoundary(L"нуовую", L' ');
    AppTestAccess::processEvent(app, ev);

    CHECK(AppTestAccess::deferredActive(app));
    CHECK(AppTestAccess::deferredKind(app) == ActionKind::Typo);
    CHECK_EQ_STR(AppTestAccess::deferredReplacement(app), L"новую");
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
        CHECK_EQ_STR(inj.text, L"новую");
        CHECK(inj.trailingChar == L' ');
        CHECK(inj.trailingVk == 0);
        CHECK(!inj.releaseModifiers);
    }
    CHECK(hooks.layoutSwitches.empty());
    CHECK(hooks.keys.empty());
    CHECK(hooks.sounds == 1);
    CHECK(AppTestAccess::buffer(app).word().empty());
    CHECK_EQ_STR(AppTestAccess::buffer(app).lastWord(), L"новую");
    CHECK(AppTestAccess::buffer(app).lastSeparator() == L' ');

    const UndoSnapshot& u = AppTestAccess::undo(app);
    CHECK(u.valid);
    CHECK(!u.undone);
    CHECK_EQ_STR(u.original, L"нуовую");
    CHECK_EQ_STR(u.replaced, L"новую");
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
    CHECK(hooks.sounds == 1);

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

        const HookEvent ev = controlBoundary(L"чререз", VK_RETURN);
        AppTestAccess::processEvent(app, ev);
        CHECK(!AppTestAccess::deferredActive(app));
        CHECK(hooks.deferredTimers == 0);
        CHECK(hooks.replacements.size() == 1);
        if (hooks.replacements.size() == 1) {
            const AppTestHooks::Injection& inj = hooks.replacements[0];
            CHECK(inj.backspaces == ev.word.size());
            CHECK_EQ_STR(inj.text, L"через");
            CHECK(inj.trailingChar == 0);
            CHECK(inj.trailingVk == VK_RETURN);
            CHECK(!inj.releaseModifiers);
        }
        CHECK(hooks.keys.empty());
        CHECK(hooks.layoutSwitches.empty());
        CHECK(hooks.sounds == 1);
        CHECK(!AppTestAccess::undo(app).valid);
    }

    // Both automatic modes disabled: no plan, no deferred replacement; the
    // swallowed control key is re-injected and undo is invalidated.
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
        AppTestAccess::processEvent(app, printableBoundary(L"нуовую", L' '));
        CHECK(!AppTestAccess::deferredActive(app));
        CHECK(hooks.deferredTimers == 0);
        CHECK(hooks.replacements.empty());
        CHECK(hooks.keys.empty());
        CHECK(!AppTestAccess::undo(app).valid);

        AppTestAccess::setUndoValid(app, true);
        AppTestAccess::processEvent(app, controlBoundary(L"нуовую", VK_TAB));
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

        AppTestAccess::processEvent(app, printableBoundary(L"нуовую", L' '));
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
