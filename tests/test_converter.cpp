#include "test_util.h"

#include "converter.h"

TEST(converter_en_to_ru) {
    CHECK_EQ_STR(converter::convert(L"ghbdtn", Lang::En, Lang::Ru), L"привет");
    CHECK_EQ_STR(converter::convert(L"Ghbdtn", Lang::En, Lang::Ru), L"Привет");
    CHECK_EQ_STR(converter::convert(L"hello", Lang::En, Lang::Ru), L"руддщ");
    CHECK_EQ_STR(converter::convert(L"Hello", Lang::En, Lang::Ru), L"Руддщ");
}

TEST(converter_ru_to_en) {
    CHECK_EQ_STR(converter::convert(L"привет", Lang::Ru, Lang::En), L"ghbdtn");
    CHECK_EQ_STR(converter::convert(L"Привет", Lang::Ru, Lang::En), L"Ghbdtn");
    CHECK_EQ_STR(converter::convert(L"ПРИВЕТ", Lang::Ru, Lang::En), L"GHBDTN");
    CHECK_EQ_STR(converter::convert(L"Ёлка", Lang::Ru, Lang::En), L"`krf");
    CHECK_EQ_STR(converter::convert(L"руддщ", Lang::Ru, Lang::En), L"hello");
    CHECK_EQ_STR(converter::convert(L"Руддщ", Lang::Ru, Lang::En), L"Hello");
}

TEST(converter_special_chars) {
    CHECK_EQ_STR(converter::convert(L"ё", Lang::Ru, Lang::En), L"`");
    CHECK_EQ_STR(converter::convert(L"`", Lang::En, Lang::Ru), L"ё");
    CHECK_EQ_STR(converter::convert(L"123 !?", Lang::En, Lang::Ru), L"123 !?");
    CHECK_EQ_STR(converter::convert(L"ufl.rf", Lang::En, Lang::Ru), L"гадюка");
    CHECK_EQ_STR(converter::convert(L"ghbdtn/", Lang::En, Lang::Ru), L"привет.");
    CHECK_EQ_STR(converter::convert(L"`;", Lang::En, Lang::Ru), L"ёж");
    CHECK(converter::isLayoutSymbol(L'.'));
    CHECK(converter::isLayoutSymbol(L'/'));
    CHECK(!converter::isLayoutSymbol(L'-'));
    CHECK_EQ_STR(converter::convert(L"привет, мир", Lang::Ru, Lang::En), L"ghbdtn, vbh");
    CHECK(converter::hasCyrillic(L"привет"));
    CHECK(!converter::hasCyrillic(L"ghbdtn"));
    CHECK(converter::hasLatin(L"ghbdtn"));
    CHECK(!converter::hasLatin(L"привет"));

    // Trailing punctuation follows the layout switch like the same key would.
    CHECK(converter::mapBoundaryChar(L'&', Lang::En, Lang::Ru) == L'?');
    CHECK(converter::mapBoundaryChar(L'$', Lang::En, Lang::Ru) == L';');
    CHECK(converter::mapBoundaryChar(L'^', Lang::En, Lang::Ru) == L':');
    CHECK(converter::mapBoundaryChar(L'@', Lang::En, Lang::Ru) == L'"');
    CHECK(converter::mapBoundaryChar(L'?', Lang::En, Lang::Ru) == L',');
    CHECK(converter::mapBoundaryChar(L'?', Lang::Ru, Lang::En) == L'&');
    CHECK(converter::mapBoundaryChar(L' ', Lang::En, Lang::Ru) == L' ');
}
