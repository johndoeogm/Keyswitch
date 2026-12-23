#include "test_util.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "hotkeys.h"
#include "input_buffer.h"
#include "rules.h"
#include "settings.h"

TEST(e2_double_capital_fix) {
    std::wstring fixed;
    CHECK(rules::fixDoubleCapital(L"ПРивет", fixed));
    CHECK_EQ_STR(fixed, L"Привет");
    CHECK(rules::fixDoubleCapital(L"HEllo", fixed));
    CHECK_EQ_STR(fixed, L"Hello");
    CHECK(rules::fixDoubleCapital(L"ЩЁлка", fixed));
    CHECK_EQ_STR(fixed, L"Щёлка");
}

TEST(e2_no_change_cases) {
    std::wstring fixed;
    CHECK(!rules::fixDoubleCapital(L"ПРИВЕТ", fixed));
    CHECK(!rules::fixDoubleCapital(L"Hello", fixed));
    CHECK(!rules::fixDoubleCapital(L"Привет", fixed));
    CHECK(!rules::fixDoubleCapital(L"ПРиветМир", fixed));
    CHECK(!rules::fixDoubleCapital(L"ПРиВЕТ", fixed));
    CHECK(!rules::fixDoubleCapital(L"П1ивет", fixed));
}

TEST(h1_token_filters) {
    CHECK(rules::isSafeForAutoSwitch(L"ghbdtn"));
    CHECK(rules::isSafeForAutoSwitch(L"привет"));
    CHECK(rules::isSafeForAutoSwitch(L"ufl.rf"));
    CHECK(rules::isSafeForAutoSwitch(L"ghbdtn/"));
    CHECK(rules::isSafeForAutoSwitch(L"`;"));
    CHECK(!rules::isSafeForAutoSwitch(L"a/b"));
    CHECK(!rules::isSafeForAutoSwitch(L"."));
    CHECK(!rules::isSafeForAutoSwitch(L"ghbdtn1"));
    CHECK(!rules::isSafeForAutoSwitch(L"test@example.com"));
    CHECK(!rules::isSafeForAutoSwitch(L"http://example.com"));
    CHECK(!rules::isSafeForAutoSwitch(L"www.example.com"));
    CHECK(!rules::isUrlLikeToken(L"ghbdtn"));
    CHECK(rules::isUrlLikeToken(L"http://x"));
    CHECK(rules::isUrlLikeToken(L"a@b"));
    CHECK(rules::hasForbiddenTokenChars(L"abc123"));
    CHECK(!rules::hasForbiddenTokenChars(L"abc"));

    // Single letters are manual-only.
    CHECK(!rules::isSafeForAutoSwitch(L"b"));
    CHECK(!rules::isSafeForAutoSwitch(L"и"));
    CHECK(rules::isSafeForManualSwitch(L"b"));
    CHECK(rules::isSafeForManualSwitch(L"и"));
    CHECK(rules::isSafeForManualSwitch(L"ghbdtn"));
    CHECK(!rules::isSafeForManualSwitch(L"."));
    CHECK(!rules::isSafeForManualSwitch(L"1"));
    CHECK(!rules::isSafeForManualSwitch(L""));
    CHECK(!rules::isSafeForManualSwitch(L"a/b"));
}

TEST(hotkeys_serialization) {
    Hotkey hk = defaultHotkeyConvert();
    CHECK_EQ_STR(hotkeyToString(hk), L"PAUSE");
    CHECK_EQ_STR(hotkeyToString(defaultHotkeyUndo()), L"CTRL+PAUSE");

    Hotkey parsed;
    CHECK(hotkeyFromString(L"ctrl+pause", parsed));
    CHECK(parsed == defaultHotkeyUndo());
    CHECK(hotkeyFromString(L"PAUSE", parsed));
    CHECK(parsed == defaultHotkeyConvert());
    CHECK(hotkeyFromString(L"ALT+F9", parsed));
    CHECK(parsed.vk == VK_F9 && parsed.alt && !parsed.ctrl && !parsed.shift);
    CHECK(!hotkeyFromString(L"", parsed));
    CHECK(!hotkeyFromString(L"BOGUS", parsed));
    CHECK(!hotkeyFromString(L"CTRL+", parsed));
}

TEST(settings_roundtrip) {
    Settings s;
    s.enabled = false;
    s.sound = false;
    s.autostart = true;
    s.hotkeyConvert = defaultHotkeyConvert();
    s.hotkeyConvert.vk = VK_F8;
    s.hotkeyUndo = defaultHotkeyUndo();
    s.hotkeyUndo.ctrl = true;
    s.hotkeyUndo.shift = false;
    s.hotkeyUndo.alt = true;

    std::string ini = serializeSettings(s);
    Settings parsed;
    parseSettings(ini, parsed);
    CHECK(parsed.enabled == s.enabled);
    CHECK(parsed.sound == s.sound);
    CHECK(parsed.autostart == s.autostart);
    CHECK(parsed.hotkeyConvert == s.hotkeyConvert);
    CHECK(parsed.hotkeyUndo == s.hotkeyUndo);

    Settings defaults;
    parseSettings("", defaults);
    CHECK(defaults.enabled);
    CHECK(defaults.sound);
    CHECK(!defaults.autostart);
    CHECK(defaults.hotkeyConvert == defaultHotkeyConvert());
    CHECK(defaults.hotkeyUndo == defaultHotkeyUndo());
}

TEST(settings_ignores_unknown_lines) {
    Settings s;
    parseSettings("# comment\r\nfoo=bar\r\nenabled=0\r\nsound=1\r\n", s);
    CHECK(!s.enabled);
    CHECK(s.sound);
}

TEST(input_buffer_basic) {
    InputBuffer b;
    b.append(L'g');
    b.append(L'h');
    CHECK_EQ_STR(b.word(), L"gh");
    b.backspace();
    CHECK_EQ_STR(b.word(), L"g");
    b.backspace();
    b.backspace();
    CHECK(b.empty());
    b.reset();
    CHECK(b.empty());
}

TEST(input_buffer_last_word) {
    InputBuffer b;
    b.append(L'b');
    b.commitBoundary(L' ');
    CHECK(b.empty());
    CHECK(b.hasLastWord());
    CHECK_EQ_STR(b.lastWord(), L"b");
    CHECK(b.lastSeparator() == L' ');

    // Typing and deleting a new token keeps the previous one remembered.
    b.append(L'x');
    b.backspace();
    CHECK(b.hasLastWord());
    CHECK_EQ_STR(b.lastWord(), L"b");
    // Backspacing the separator itself forgets the previous token.
    b.backspace();
    CHECK(!b.hasLastWord());
    CHECK(b.lastSeparator() == 0);

    // Auto-conversion updates the remembered token.
    b.append(L'g');
    b.commitBoundary(L' ');
    b.setLastWord(L"п");
    CHECK_EQ_STR(b.lastWord(), L"п");
    CHECK(b.lastSeparator() == L' ');

    // A second separator moves the caret away from the token.
    b.commitBoundary(L' ');
    CHECK(!b.hasLastWord());
    b.append(L'q');
    b.commitBoundary(L' ');
    b.reset();
    CHECK(!b.hasLastWord());
}
