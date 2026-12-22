#pragma once

#include <string>

enum class Lang { En, Ru };

namespace converter {

Lang opposite(Lang l);

// Convert one character between layouts (ru <-> en), preserving case.
wchar_t mapChar(wchar_t c, Lang from, Lang to);

// Convert whole text between layouts.
std::wstring convert(const std::wstring& text, Lang from, Lang to);

// True if the character has a layout counterpart in the target language.
bool isConvertible(wchar_t c, Lang from, Lang to);

bool hasCyrillic(const std::wstring& text);
bool hasLatin(const std::wstring& text);
bool hasAnyLayoutLetter(const std::wstring& text);

} // namespace converter
