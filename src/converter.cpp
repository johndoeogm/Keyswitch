#include "converter.h"

#include "unicode_case.h"

namespace converter {

namespace {

const wchar_t kEnLower[] = L"qwertyuiop[]asdfghjkl;'zxcvbnm,./`";
const wchar_t kRuLower[] = L"йцукенгшщзхъфывапролджэячсмитьбю.ё";

static_assert(sizeof(kEnLower) == sizeof(kRuLower), "layout tables must match");

bool isRuLetter(wchar_t c) {
    return (c >= 0x0400 && c <= 0x04FF);
}

bool isEnLetter(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
}

} // namespace

Lang opposite(Lang l) { return l == Lang::En ? Lang::Ru : Lang::En; }

wchar_t mapChar(wchar_t c, Lang from, Lang to) {
    if (from == to) return c;

    wchar_t lower = uc::toLower(c);
    bool upper = uc::isUpper(c);

    const wchar_t* src = (from == Lang::En) ? kEnLower : kRuLower;
    const wchar_t* dst = (from == Lang::En) ? kRuLower : kEnLower;

    for (size_t i = 0; src[i] != 0; ++i) {
        if (src[i] == lower) {
            wchar_t out = dst[i];
            if (upper) out = uc::toUpper(out);
            return out;
        }
    }
    return c;
}

std::wstring convert(const std::wstring& text, Lang from, Lang to) {
    std::wstring out;
    out.reserve(text.size());
    for (wchar_t c : text) out.push_back(mapChar(c, from, to));
    return out;
}

bool isConvertible(wchar_t c, Lang from, Lang to) {
    return mapChar(c, from, to) != c;
}

bool isLayoutSymbol(wchar_t c) {
    static const wchar_t kSymbols[] = L",./;'\\[]`";
    for (const wchar_t* s = kSymbols; *s; ++s)
        if (*s == c) return true;
    return false;
}

wchar_t mapBoundaryChar(wchar_t c, Lang from, Lang to) {
    if (from == to) return c;
    if (from == Lang::En && to == Lang::Ru) {
        switch (c) {
            case L'@': return L'"';
            case L'#': return L'\x2116'; // №
            case L'$': return L';';
            case L'^': return L':';
            case L'&': return L'?';
            case L'?': return L',';
            case L'~': return L'\x0401'; // Ё
            default: return c;
        }
    }
    if (from == Lang::Ru && to == Lang::En) {
        switch (c) {
            case L'"': return L'@';
            case L'\x2116': return L'#';
            case L';': return L'$';
            case L':': return L'^';
            case L'?': return L'&';
            case L'\x0401': return L'~';
            default: return c;
        }
    }
    return c;
}

bool hasCyrillic(const std::wstring& text) {
    for (wchar_t c : text)
        if (isRuLetter(c)) return true;
    return false;
}

bool hasLatin(const std::wstring& text) {
    for (wchar_t c : text)
        if (isEnLetter(c)) return true;
    return false;
}

bool hasAnyLayoutLetter(const std::wstring& text) {
    return hasCyrillic(text) || hasLatin(text);
}

} // namespace converter
