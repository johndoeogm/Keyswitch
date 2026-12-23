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
    // Common English inflections must stay English.
    CHECK(detector::detect(L"testing", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"switches", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"problems", Lang::En) == Decision::Keep);
}

TEST(detector_short_and_ambiguous_kept) {
    CHECK(detector::detect(L"aa", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"gh", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"ф", Lang::Ru) == Decision::Keep);
    CHECK(detector::detect(L"цц", Lang::Ru) == Decision::Keep);
    CHECK(detector::detect(L"xyz", Lang::En) == Decision::Keep);
}

TEST(detector_common_words_heuristic) {
    // "nsrdf" -> "тыква", "ker" -> "лук", "rjat" -> "кофе": real words that
    // must be detected even if absent from the compact word list.
    CHECK(detector::detect(L"nsrdf", Lang::En) == Decision::SwitchToRu);
    CHECK(detector::detect(L"ker", Lang::En) == Decision::SwitchToRu);
    CHECK(detector::detect(L"rjat", Lang::En) == Decision::SwitchToRu);
    // Imperative/past forms of "сделать" and short function words.
    CHECK(detector::detect(L"cltkfq", Lang::En) == Decision::SwitchToRu);
    CHECK(detector::detect(L"cltkfk", Lang::En) == Decision::SwitchToRu);
    CHECK(detector::detect(L"yt", Lang::En) == Decision::SwitchToRu);
    // Two- and three-letter Russian words from the dictionary.
    CHECK(detector::detect(L"fe", Lang::En) == Decision::SwitchToRu); // ау
    CHECK(detector::detect(L"lj", Lang::En) == Decision::SwitchToRu); // до
    CHECK(detector::detect(L"nf", Lang::En) == Decision::SwitchToRu); // та
    CHECK(detector::detect(L"fq", Lang::En) == Decision::SwitchToRu); // ай
    // Keyboard sequences are not words and must be left alone.
    CHECK(detector::detect(L"qwerty", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"asdf", Lang::En) == Decision::Keep);
}

TEST(detector_words_with_layout_symbols) {
    // "ufl.rf" typed with EN layout is "гадюка" (period key is "ю" in RU).
    CHECK(detector::detect(L"ufl.rf", Lang::En) == Decision::SwitchToRu);
    CHECK(detector::detect(L"Ufl.rf", Lang::En) == Decision::SwitchToRu);
    // "/" in EN layout is "." in RU layout.
    CHECK(detector::detect(L"ghbdtn/", Lang::En) == Decision::SwitchToRu);
    // English words followed by punctuation stay untouched.
    CHECK(detector::detect(L"hello.", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"world,", Lang::En) == Decision::Keep);
    // Domains/paths with dots are not words.
    CHECK(detector::detect(L"example.com", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"www.example.com", Lang::En) == Decision::Keep);
    // "`;" -> "ёж": words made only of layout symbols.
    CHECK(detector::detect(L"`;", Lang::En) == Decision::SwitchToRu);
    CHECK(detector::detect(L"t`", Lang::En) == Decision::SwitchToRu); // её
    CHECK(detector::detect(L".", Lang::En) == Decision::Keep);
    CHECK(detector::detect(L"/", Lang::En) == Decision::Keep);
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
