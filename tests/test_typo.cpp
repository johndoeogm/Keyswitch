#include "test_util.h"

#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "ru_dictionary.h"
#include "typo_corrector.h"

namespace {

// Loads res/ru_words.txt into the ru_dictionary module once and returns a
// lookup lambda over it. Used for tests that exercise the real shipped list.
typo::Lookup realDictionaryLookup() {
    static bool loaded = false;
    if (!loaded) {
        const std::string path = std::string(KS_SOURCE_DIR) + "/res/ru_words.txt";
        std::ifstream ifs(path, std::ios::binary);
        std::string data((std::istreambuf_iterator<char>(ifs)),
                         std::istreambuf_iterator<char>());
        ru_dictionary::loadFromUtf8(data.data(), data.size());
        loaded = true;
    }
    return [](const std::wstring& w) { return ru_dictionary::contains(w); };
}

std::set<std::wstring> sampleWords() {
    return {
        L"новую", L"функцию", L"первой", L"вселенной", L"смешанный",
        L"через", L"первый", L"раз", L"все", L"это", L"привет",
    };
}

typo::Lookup setLookup(std::set<std::wstring> words) {
    return [words = std::move(words)](const std::wstring& w) {
        return words.count(w) != 0;
    };
}

} // namespace

// Verifies the generated embedded-dictionary source file committed in res/.
TEST(ru_words_file_format_and_control_words) {
    const std::string path = std::string(KS_SOURCE_DIR) + "/res/ru_words.txt";
    std::ifstream ifs(path, std::ios::binary);
    CHECK(ifs.good());
    if (!ifs) return;

    std::vector<std::string> lines;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    CHECK(!lines.empty());
    CHECK(lines.size() > 30000);
    CHECK(lines.size() < 120000);

    auto isRussianLower = [](const std::string& s) {
        if (s.size() < 4 || (s.size() % 2) != 0) return false; // 2..32 letters
        if (s.size() / 2 < 2 || s.size() / 2 > 32) return false;
        for (size_t i = 0; i < s.size(); i += 2) {
            unsigned char a = static_cast<unsigned char>(s[i]);
            unsigned char b = static_cast<unsigned char>(s[i + 1]);
            if (a != 0xD0 && a != 0xD1) return false;
            if (b < 0x80 || b > 0xBF) return false;
            // Lowercase Cyrillic: а-я = D0 B0..D1 8F, ё = D1 91.
            if (a == 0xD0 && b < 0xB0) return false;
            if (a == 0xD1 && b > 0x91) return false;
        }
        return true;
    };

    bool sortedUnique = true;
    bool allValid = true;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (!isRussianLower(lines[i])) {
            allValid = false;
            std::cerr << "  invalid line: " << lines[i] << "\n";
            break;
        }
        if (i > 0 && !(lines[i - 1] < lines[i])) {
            sortedUnique = false;
            std::cerr << "  not sorted/unique at line " << i << "\n";
            break;
        }
    }
    CHECK(allValid);
    CHECK(sortedUnique);

    std::set<std::string> set(lines.begin(), lines.end());
    const char* required[] = {
        "новую", "функцию", "первой", "вселенную", "вселенной",
        "смешанный", "через", "первый", "раз", "йод",
        "привет", "слово", "это", "как", "что", "все",
    };
    for (const char* w : required) {
        if (!set.count(w)) {
            std::cerr << "  missing control word: " << w << "\n";
            CHECK(false);
        }
    }
}

TEST(ru_dictionary_load_and_lookup) {
    ru_dictionary::reset();
    CHECK(!ru_dictionary::isLoaded());
    CHECK(!ru_dictionary::contains(L"слово"));

    // BOM, CRLF, empty lines and uppercase lookup.
    const std::string data =
        "\xEF\xBB\xBF" "альфа\n"
        "\n"
        "бета\r\n"
        "гамма\n";
    CHECK(ru_dictionary::loadFromUtf8(data.data(), data.size()));
    CHECK(ru_dictionary::isLoaded());
    CHECK(ru_dictionary::contains(L"альфа"));
    CHECK(ru_dictionary::contains(L"БЕТА"));
    CHECK(ru_dictionary::contains(L"Гамма"));
    CHECK(!ru_dictionary::contains(L"дельта"));
    CHECK(!ru_dictionary::contains(L""));
    CHECK(ru_dictionary::size() == 3);

    // Invalid UTF-8 lines are skipped, valid lines on both sides survive.
    const std::string bad = "слово\n\xFF\xFE\n\xD0\nещё\n";
    CHECK(ru_dictionary::loadFromUtf8(bad.data(), bad.size()));
    CHECK(ru_dictionary::isLoaded());
    CHECK(ru_dictionary::contains(L"слово"));
    CHECK(ru_dictionary::contains(L"ещё"));
    CHECK(!ru_dictionary::contains(L"\xFF"));

    // Empty input leaves the module unloaded and harmless.
    CHECK(!ru_dictionary::loadFromUtf8("", 0));
    CHECK(!ru_dictionary::isLoaded());
    CHECK(!ru_dictionary::contains(L"слово"));

    // init(nullptr) must not crash.
    ru_dictionary::init(nullptr);
    CHECK(!ru_dictionary::isLoaded());
    CHECK(!ru_dictionary::contains(L"слово"));
    ru_dictionary::reset();
}

TEST(typo_corrector_required_examples) {
    typo::Lookup dict = realDictionaryLookup();

    typo::Correction c = typo::correctWord(L"нуовую", dict);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"новую");
    // "нуовую" has an extra "у" (6 letters -> 5), so this is a deletion.
    CHECK(c.kind == typo::Kind::Delete);
    CHECK(!c.insertsAtEnd);

    c = typo::correctWord(L"функицю", dict);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"функцию");
    CHECK(c.kind == typo::Kind::Transpose);

    c = typo::correctWord(L"первйо", dict);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"первой");

    c = typo::correctWord(L"вслеенной", dict);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"вселенной");

    c = typo::correctWord(L"чререз", dict);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"через");
    CHECK(c.kind == typo::Kind::Delete);

    c = typo::correctWord(L"смешаный", dict);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"смешанный");
    CHECK(c.kind == typo::Kind::Insert);
    CHECK(!c.insertsAtEnd);
}

TEST(typo_corrector_forbids_substitution_and_keeps_words) {
    typo::Lookup dict = realDictionaryLookup();

    typo::Correction c = typo::correctWord(L"карова", dict);
    CHECK(!c.changed);
    CHECK(c.forbiddenSubstitution);
    c = typo::correctWord(L"превет", dict);
    CHECK(!c.changed);
    CHECK(c.forbiddenSubstitution);

    // An ambiguous allowed edit is not reported as a substitution skip.
    typo::Lookup ambig = setLookup({L"аб", L"баб"});
    c = typo::correctWord(L"абб", ambig);
    CHECK(!c.changed);
    CHECK(!c.forbiddenSubstitution);

    const wchar_t* unchanged[] = {
        L"новую", L"функцию", L"первой", L"вселенной", L"смешанный", L"через",
    };
    for (const wchar_t* w : unchanged) {
        c = typo::correctWord(w, dict);
        if (c.changed) {
            std::cerr << "  changed dictionary word\n";
            CHECK(false);
        }
    }
}

TEST(typo_corrector_case_restoration) {
    typo::Lookup dict = realDictionaryLookup();

    typo::Correction c = typo::correctWord(L"Нуовую", dict);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"Новую");

    c = typo::correctWord(L"НУОВУЮ", dict);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"НОВУЮ");

    c = typo::correctWord(L"НуОвую", dict);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"Новую");

    // Mixed-case dictionary word is protected.
    c = typo::correctWord(L"ВСе", dict);
    CHECK(!c.changed);
}

TEST(typo_corrector_ambiguity_and_filters) {
    // Two different valid candidates: deletion "аб" and transposition "баб".
    typo::Lookup ambig = setLookup({L"аб", L"баб"});
    typo::Correction c = typo::correctWord(L"абб", ambig);
    CHECK(!c.changed);

    // Non-Russian / mixed / digits / symbols / too short / too long.
    typo::Lookup any = [](const std::wstring&) { return true; };
    const std::wstring longWord(33, L'а');
    const wchar_t* skipped[] = {
        L"", L"а", L"a", L"и", L"ghbdtn", L"тест1", L"тест-тест", L"тест.",
        L"тестa", longWord.c_str(),
    };
    for (const wchar_t* w : skipped) {
        CHECK(!typo::isRussianWordToken(w));
        c = typo::correctWord(w, any);
        if (c.changed) {
            std::cerr << "  corrected invalid token\n";
            CHECK(false);
        }
    }
    CHECK(typo::isRussianWordToken(L"нуовую"));
    CHECK(typo::isRussianWordToken(L"Нуовую"));
    CHECK(typo::isRussianWordToken(L"ёж"));
    CHECK(typo::isRussianWordToken(L"Ёж"));
}

TEST(typo_corrector_inserts_at_end) {
    typo::Lookup dict = setLookup({L"привет"});
    typo::Correction c = typo::correctWord(L"приве", dict);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"привет");
    CHECK(c.kind == typo::Kind::Insert);
    CHECK(c.insertsAtEnd);

    typo::Lookup dict2 = setLookup({L"смешанный"});
    c = typo::correctWord(L"смешаный", dict2);
    CHECK(c.changed);
    CHECK_EQ_STR(c.replacement, L"смешанный");
    CHECK(c.kind == typo::Kind::Insert);
    CHECK(!c.insertsAtEnd);
}

TEST(typo_split_pair_basic) {
    typo::Lookup dict = setLookup({L"первый", L"раз"});
    std::wstring outPrev, outNext;
    CHECK(typo::correctSplitPair(L"первы", L' ', L"йраз", outPrev, outNext, dict));
    CHECK_EQ_STR(outPrev, L"первый");
    CHECK_EQ_STR(outNext, L"раз");

    // No second valid word: no transfer.
    outPrev.clear();
    outNext.clear();
    CHECK(!typo::correctSplitPair(L"первы", L' ', L"йод", outPrev, outNext, dict));

    // Case restoration: sentence case and all caps.
    CHECK(typo::correctSplitPair(L"Первы", L' ', L"Йраз", outPrev, outNext, dict));
    CHECK_EQ_STR(outPrev, L"Первый");
    CHECK_EQ_STR(outNext, L"Раз");
    CHECK(typo::correctSplitPair(L"ПЕРВЫ", L' ', L"ЙРАЗ", outPrev, outNext, dict));
    CHECK_EQ_STR(outPrev, L"ПЕРВЫЙ");
    CHECK_EQ_STR(outNext, L"РАЗ");

    // Punctuation separator or too-short next word do not split.
    CHECK(!typo::correctSplitPair(L"первы", L',', L"йраз", outPrev, outNext, dict));
    CHECK(!typo::correctSplitPair(L"первы", L' ', L"я", outPrev, outNext, dict));
    CHECK(!typo::correctSplitPair(L"", L' ', L"йраз", outPrev, outNext, dict));

    // Meaningful pair of dictionary words is not touched.
    typo::Lookup both = setLookup({L"все", L"это", L"всеэ", L"то"});
    CHECK(!typo::correctSplitPair(L"все", L' ', L"это", outPrev, outNext, both));
}

TEST(typo_split_pair_with_real_dictionary) {
    typo::Lookup dict = realDictionaryLookup();
    std::wstring outPrev, outNext;
    CHECK(typo::correctSplitPair(L"первы", L' ', L"йраз", outPrev, outNext, dict));
    CHECK_EQ_STR(outPrev, L"первый");
    CHECK_EQ_STR(outNext, L"раз");
    CHECK(!typo::correctSplitPair(L"первы", L' ', L"йод", outPrev, outNext, dict));
}
