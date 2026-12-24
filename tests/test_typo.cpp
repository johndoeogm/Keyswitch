#include "test_util.h"

#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "ru_dictionary.h"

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
