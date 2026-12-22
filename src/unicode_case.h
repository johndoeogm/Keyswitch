#pragma once

// Locale-independent case helpers for Latin and Russian Cyrillic letters.
// The app never calls setlocale(), so <cwctype> functions must not be used
// for user text (in the default "C" locale they do not handle Cyrillic).
namespace uc {

constexpr bool isLatin(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
}

constexpr bool isCyrillicRange(wchar_t c) { return c >= 0x0400 && c <= 0x04FF; }

constexpr bool isLetter(wchar_t c) { return isLatin(c) || isCyrillicRange(c); }

constexpr bool isUpper(wchar_t c) {
    if (c >= L'A' && c <= L'Z') return true;
    if (c >= 0x0410 && c <= 0x042F) return true; // А..Я
    if (c == 0x0401) return true;                // Ё
    return false;
}

constexpr bool isLower(wchar_t c) {
    if (c >= L'a' && c <= L'z') return true;
    if (c >= 0x0430 && c <= 0x044F) return true; // а..я
    if (c == 0x0451) return true;                // ё
    return false;
}

constexpr wchar_t toLower(wchar_t c) {
    if (c >= L'A' && c <= L'Z') return static_cast<wchar_t>(c + 32);
    if (c >= 0x0410 && c <= 0x042F) return static_cast<wchar_t>(c + 32);
    if (c == 0x0401) return static_cast<wchar_t>(0x0451);
    return c;
}

constexpr wchar_t toUpper(wchar_t c) {
    if (c >= L'a' && c <= L'z') return static_cast<wchar_t>(c - 32);
    if (c >= 0x0430 && c <= 0x044F) return static_cast<wchar_t>(c - 32);
    if (c == 0x0451) return static_cast<wchar_t>(0x0401);
    return c;
}

} // namespace uc
