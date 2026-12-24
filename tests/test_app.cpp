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
    static App::ActionPlan decide(App& app, const std::wstring& word, HWND fg) {
        return app.decideAction(word, fg);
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
