#pragma once

#include <functional>
#include <string>

namespace typo {

enum class Kind { None, Transpose, Delete, Insert };

struct Correction {
    bool changed = false;
    std::wstring replacement;
    Kind kind = Kind::None;
    bool insertsAtEnd = false;
    // True when the word is not a dictionary word and has no allowed
    // one-edit correction, but a dictionary word exists via a single-letter
    // substitution (which is intentionally forbidden).
    bool forbiddenSubstitution = false;
};

using Lookup = std::function<bool(const std::wstring&)>;

// True for a non-empty Russian word of 2..32 letters (а-я, А-Я, ё, Ё).
bool isRussianWordToken(const std::wstring& word);

// Corrects one Russian word using at most one edit: swap two adjacent letters,
// delete one letter, or insert one letter (including consonant doubling).
// Existing dictionary words and ambiguous candidates are left unchanged.
Correction correctWord(const std::wstring& word);
Correction correctWord(const std::wstring& word, const Lookup& lookup);

// Moves the first letter of `next` onto the end of `prev` when that turns both
// into dictionary words, e.g. "первы йраз" -> "первый раз".
bool correctSplitPair(const std::wstring& prev, wchar_t sep,
                      const std::wstring& next,
                      std::wstring& outPrev, std::wstring& outNext);
bool correctSplitPair(const std::wstring& prev, wchar_t sep,
                      const std::wstring& next,
                      std::wstring& outPrev, std::wstring& outNext,
                      const Lookup& lookup);

} // namespace typo
