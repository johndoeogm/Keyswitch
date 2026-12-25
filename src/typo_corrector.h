#pragma once

#include <functional>
#include <string>

namespace typo {

enum class Kind { None, Transpose, InsertDouble };

struct Correction {
    bool changed = false;
    std::wstring replacement;
    Kind kind = Kind::None;
    // True when the word is not a dictionary word and has no allowed
    // one-edit correction, but a dictionary word exists via a single-letter
    // substitution (which is intentionally forbidden).
    bool forbiddenSubstitution = false;
};

using Lookup = std::function<bool(const std::wstring&)>;

// True for a non-empty Russian word of 2..32 letters (а-я, А-Я, ё, Ё).
bool isRussianWordToken(const std::wstring& word);

// Corrects one Russian word. Only two narrowly scoped edits are allowed:
// swapping two adjacent letters (same length), and duplicating an adjacent
// consonant ("смешаный" -> "смешанный"). All other insertions, deletions and
// substitutions are forbidden. Existing dictionary words and ambiguous
// candidates are left unchanged.
Correction correctWord(const std::wstring& word);
Correction correctWord(const std::wstring& word, const Lookup& lookup);

} // namespace typo
