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

bool isRussianConsonant(wchar_t c) {
    switch (c) {
        case L'б': case L'в': case L'г': case L'д': case L'ж': case L'з':
        case L'й': case L'к': case L'л': case L'м': case L'н': case L'п':
        case L'р': case L'с': case L'т': case L'ф': case L'х': case L'ц':
        case L'ч': case L'ш': case L'щ':
            return true;
        default:
            return false;
    }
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
    auto addCandidate = [&](std::wstring cand, Kind kind) {
        candidates.emplace(std::move(cand), Candidate{kind});
    };

    // Allowed same-length edit: swap two adjacent letters.
    for (size_t i = 0; i + 1 < len; ++i) {
        if (lower[i] == lower[i + 1]) continue;
        std::wstring cand = lower;
        std::swap(cand[i], cand[i + 1]);
        addCandidate(std::move(cand), Kind::Transpose);
    }

    // Allowed insertion only for a doubled consonant: duplicate a consonant
    // that is already in the word ("смешаный" -> "смешанный"). Deletions,
    // vowel/sign doubling and all other insertions are never generated.
    for (size_t i = 0; i < len; ++i) {
        const wchar_t c = lower[i];
        if (!isRussianConsonant(c)) continue;
        std::wstring cand = lower;
        cand.insert(i, 1, c);
        addCandidate(std::move(cand), Kind::InsertDouble);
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
    result.replacement = applyCase(word, winnerCand);
    return result;
}

Correction correctWord(const std::wstring& word) {
    return correctWord(word, defaultLookup());
}

} // namespace typo
