#include "test_util.h"

#include "layout_detector.h"

using detector::Decision;

TEST(detector_en_typo_to_ru) {
    // "ghbdtn" typed while EN layout is active -> should become "привет".
    CHECK(detector::detect(L"ghbdtn", Lang::En) == Decision::SwitchToRu);
    CHECK(detector::detect(L"Ghbdtn", Lang::En) == Decision::SwitchToRu);
    CHECK(detector::detect(L"HELLO_WORLD_LIKE", Lang::En) == Decision::Keep);
}

TEST(detector_ru_typo_to_en) {
    // "руддщ" typed while RU layout is active -> should become "hello".
    CHECK(detector::detect(L"руддщ", Lang::Ru) == Decision::SwitchToEn);
    CHECK(detector::detect(L"Руддщ", Lang::Ru) == Decision::SwitchToEn);
}

TEST(detector_valid_words_kept) {
    CHECK(detector::detect(L"привет", Lang::Ru) == Decision::Keep);
    CHECK(detector::detect(L"Привет", Lang::Ru) == Decision::Keep);
    CHECK(detector::detect(L"hello", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"Hello", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"world", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"мир", Lang::Ru) == Decision::Keep);
}

TEST(detector_short_and_ambiguous_kept) {
    CHECK(detector::detect(L"aa", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"gh", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"ф", Lang::Ru) == Decision::Keep);
    CHECK(detector::detect(L"цц", Lang::Ru) == Decision::Keep);
    CHECK(detector::detect(L"xyz", Lang::En) == Decision::Keep);
}

TEST(detector_rejects_tokens_with_symbols) {
    CHECK(detector::detect(L"ghbdtn1", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"http://ghbdtn", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"user@example", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"hello-world", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"", Lang::En) == Decision::Keep);
    CHECK(detector::isLetterWord(L"ghbdtn"));
    CHECK(!detector::isLetterWord(L"ghbdtn1"));
}

TEST(detector_mixed_script_kept) {
    CHECK(detector::detect(L"приветhello", Lang::Ru) == Decision::Keep);
}
