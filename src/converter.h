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

// Punctuation keys that can be part of a mistyped word: on the opposite
// layout they produce letters or sentence punctuation (e.g. "." -> "ю",
// "/" -> ".", "," -> "б"). Such characters must not split a word.
bool isLayoutSymbol(wchar_t c);

// Translate a trailing boundary character typed under `from` layout to the
// character the same key would produce under `to` layout (e.g. '&' -> '?' for
// EN->RU, since '?' lives on Shift+7 in the Russian layout).
wchar_t mapBoundaryChar(wchar_t c, Lang from, Lang to);

bool hasCyrillic(const std::wstring& text);
bool hasLatin(const std::wstring& text);
bool hasAnyLayoutLetter(const std::wstring& text);

} // namespace converter
