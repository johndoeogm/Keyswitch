#include "typo_corrector.h"

#include <unordered_map>
#include <vector>

#include "ru_dictionary.h"
#include "unicode_case.h"

namespace typo {

namespace {

const wchar_t kRussianLower[] =
    L"абвгдеёжзийклмнопрстуфхцчшщъыьэюя"; // 33 letters

bool isRussianLetter(wchar_t c) {
    return (c >= L'а' && c <= L'я') || c == L'ё' ||
           (c >= L'А' && c <= L'Я') || c == L'Ё';
}

std::wstring lowerCopy(const std::wstring& s) {
    std::wstring out = s;
    for (wchar_t& c : out) c = uc::toLower(c);
    return out;
}

std::wstring upperCopy(const std::wstring& s) {
    std::wstring out = s;
    for (wchar_t& c : out) c = uc::toUpper(c);
    return out;
}

std::wstring applyCase(const std::wstring& original, const std::wstring& candidateLower) {
    bool allUpper = true;
    bool allLower = true;
    for (wchar_t c : original) {
        if (!uc::isUpper(c)) allUpper = false;
        if (!uc::isLower(c)) allLower = false;
    }
    if (allUpper) return upperCopy(candidateLower);
    if (allLower) return candidateLower;

    bool firstUpperRestLower = !original.empty() && uc::isUpper(original[0]);
    for (size_t i = 1; i < original.size(); ++i)
        if (!uc::isLower(original[i])) firstUpperRestLower = false;
    if (firstUpperRestLower) {
        std::wstring out = candidateLower;
        if (!out.empty()) out[0] = uc::toUpper(out[0]);
        return out;
    }

    // Mixed case: capitalize the first letter if the source started with an
    // uppercase letter, otherwise keep the candidate lowercase.
    if (!original.empty() && uc::isUpper(original[0])) {
        std::wstring out = candidateLower;
        if (!out.empty()) out[0] = uc::toUpper(out[0]);
        return out;
    }
    return candidateLower;
}

struct Candidate {
    Kind kind = Kind::None;
    bool insertsAtEnd = false;
};

Lookup defaultLookup() {
    return [](const std::wstring& w) { return ru_dictionary::contains(w); };
}

} // namespace

bool isRussianWordToken(const std::wstring& word) {
    if (word.size() < 2 || word.size() > 32) return false;
    for (wchar_t c : word) {
        if (!isRussianLetter(c)) return false;
    }
    return true;
}

Correction correctWord(const std::wstring& word, const Lookup& lookup) {
    Correction result;
    if (!isRussianWordToken(word)) return result;
    const std::wstring lower = lowerCopy(word);
    if (lookup(lower)) return result; // already a dictionary word

    const size_t len = lower.size();
    std::unordered_map<std::wstring, Candidate> candidates;
    auto addCandidate = [&](std::wstring cand, Kind kind, bool insertsAtEnd) {
        auto [it, inserted] = candidates.emplace(std::move(cand), Candidate{kind, insertsAtEnd});
        if (!inserted && kind == Kind::Insert && insertsAtEnd)
            it->second.insertsAtEnd = true;
    };

    // 1. Transpose two adjacent letters.
    for (size_t i = 0; i + 1 < len; ++i) {
        if (lower[i] == lower[i + 1]) continue;
        std::wstring cand = lower;
        std::swap(cand[i], cand[i + 1]);
        addCandidate(std::move(cand), Kind::Transpose, false);
    }

    // 2. Delete one letter (result remains at least 2 letters).
    if (len > 2) {
        for (size_t i = 0; i < len; ++i) {
            std::wstring cand = lower;
            cand.erase(i, 1);
            addCandidate(std::move(cand), Kind::Delete, false);
        }
    }

    // 3. Insert one Russian letter at any position (covers consonant doubling).
    for (size_t pos = 0; pos <= len; ++pos) {
        for (const wchar_t* p = kRussianLower; *p; ++p) {
            std::wstring cand = lower;
            cand.insert(cand.begin() + static_cast<std::ptrdiff_t>(pos), *p);
            addCandidate(std::move(cand), Kind::Insert, pos == len);
        }
    }

    // Keep only dictionary candidates; exactly one is required.
    int matches = 0;
    Candidate winner;
    std::wstring winnerCand;
    for (const auto& [cand, info] : candidates) {
        if (!lookup(cand)) continue;
        ++matches;
        if (matches == 1) {
            winner = info;
            winnerCand = cand;
        }
        if (matches > 1) break;
    }
    if (matches != 1) {
        // Only classify substitution when no allowed edit candidate exists;
        // ambiguous allowed edits stay in the regular skip category.
        if (matches == 0) {
            for (size_t i = 0; i < len && !result.forbiddenSubstitution; ++i) {
                std::wstring cand = lower;
                for (const wchar_t* p = kRussianLower; *p; ++p) {
                    if (*p == lower[i]) continue;
                    cand[i] = *p;
                    if (lookup(cand)) {
                        result.forbiddenSubstitution = true;
                        break;
                    }
                }
            }
        }
        return result;
    }

    result.changed = true;
    result.kind = winner.kind;
    result.insertsAtEnd = (winner.kind == Kind::Insert) && winner.insertsAtEnd;
    result.replacement = applyCase(word, winnerCand);
    return result;
}

Correction correctWord(const std::wstring& word) {
    return correctWord(word, defaultLookup());
}

bool correctSplitPair(const std::wstring& prev, wchar_t sep,
                      const std::wstring& next,
                      std::wstring& outPrev, std::wstring& outNext,
                      const Lookup& lookup) {
    if (sep != L' ') return false;
    if (!isRussianWordToken(prev) || !isRussianWordToken(next)) return false;
    if (next.size() < 2) return false;

    std::wstring lowerPrev = lowerCopy(prev);
    std::wstring lowerNext = lowerCopy(next);
    if (lookup(lowerPrev) && lookup(lowerNext)) return false; // meaningful pair

    std::wstring a = lowerPrev + lowerNext[0];
    std::wstring b = lowerNext.substr(1);
    if (!lookup(a) || !lookup(b)) return false;

    outPrev = applyCase(prev, a);
    outNext = applyCase(next, b);
    return true;
}

bool correctSplitPair(const std::wstring& prev, wchar_t sep,
                      const std::wstring& next,
                      std::wstring& outPrev, std::wstring& outNext) {
    return correctSplitPair(prev, sep, next, outPrev, outNext, defaultLookup());
}

} // namespace typo
