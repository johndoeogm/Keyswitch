#include "ru_dictionary.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "resource.h"
#include "unicode_case.h"

namespace ru_dictionary {

namespace {

std::vector<std::wstring> g_words;
bool g_loaded = false;

std::wstring lowerCopy(const std::wstring& s) {
    std::wstring out = s;
    for (wchar_t& c : out) c = uc::toLower(c);
    return out;
}

// Strict UTF-8 -> UTF-16 decoder. Returns false on any malformed sequence
// (overlong, truncated, invalid continuation, surrogate, > U+10FFFF).
bool decodeUtf8(const char* data, size_t size, std::wstring& out) {
    out.clear();
    out.reserve(size);
    size_t i = 0;
    while (i < size) {
        unsigned char c = static_cast<unsigned char>(data[i]);
        uint32_t cp = 0;
        size_t extra = 0;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            extra = 1;
            if (cp < 0x02) return false; // overlong
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            extra = 3;
            if (cp > 0x04) return false; // > U+10FFFF
        } else {
            return false;
        }
        if (i + extra >= size) return false;
        for (size_t k = 1; k <= extra; ++k) {
            unsigned char cc = static_cast<unsigned char>(data[i + k]);
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        i += extra + 1;
        if (cp == 0) return false;
        if (cp >= 0xD800 && cp <= 0xDFFF) return false;
        if (cp < 0x80 && extra > 0) return false;
        if (cp < 0x800 && extra > 1) return false;
        if (cp < 0x10000 && extra > 2) return false;
        if (cp > 0x10FFFF) return false;
        if (extra == 0) {
            out.push_back(static_cast<wchar_t>(cp));
        } else {
            // All dictionary words are BMP Cyrillic; reject non-BMP rather than
            // producing surrogate pairs, since lookups are per wchar_t.
            if (cp > 0xFFFF) return false;
            out.push_back(static_cast<wchar_t>(cp));
        }
    }
    return true;
}

} // namespace

void reset() {
    g_words.clear();
    g_words.shrink_to_fit();
    g_loaded = false;
}

bool loadFromUtf8(const char* data, size_t size) {
    reset();
    if (!data || size == 0) return false;

    size_t pos = 0;
    // Skip UTF-8 BOM if present.
    if (size >= 3 && static_cast<unsigned char>(data[0]) == 0xEF &&
        static_cast<unsigned char>(data[1]) == 0xBB &&
        static_cast<unsigned char>(data[2]) == 0xBF)
        pos = 3;

    std::vector<std::wstring> words;
    while (pos < size) {
        size_t end = pos;
        while (end < size && data[end] != '\n') ++end;
        size_t lineLen = end - pos;
        if (lineLen > 0 && data[pos + lineLen - 1] == '\r') --lineLen;
        if (lineLen > 0) {
            std::wstring w;
            if (decodeUtf8(data + pos, lineLen, w)) {
                if (!w.empty()) words.push_back(std::move(w));
            }
            // Malformed lines are skipped.
        }
        pos = (end < size) ? end + 1 : end;
    }

    if (words.empty()) return false;
    std::sort(words.begin(), words.end());
    words.erase(std::unique(words.begin(), words.end()), words.end());
    g_words = std::move(words);
    g_loaded = true;
    return true;
}

void init(void* hInstance) {
    reset();
    HINSTANCE inst = static_cast<HINSTANCE>(hInstance);
    if (!inst) return;
    HRSRC res = FindResourceW(inst, MAKEINTRESOURCEW(IDR_DICT_RU), RT_RCDATA);
    if (!res) return;
    DWORD sz = SizeofResource(inst, res);
    if (sz == 0) return;
    HGLOBAL handle = LoadResource(inst, res);
    if (!handle) return;
    const void* ptr = LockResource(handle);
    if (!ptr) return;
    loadFromUtf8(static_cast<const char*>(ptr), static_cast<size_t>(sz));
}

bool isLoaded() { return g_loaded; }

size_t size() { return g_words.size(); }

bool contains(const std::wstring& word) {
    if (!g_loaded || word.empty()) return false;
    std::wstring lower = lowerCopy(word);
    return std::binary_search(g_words.begin(), g_words.end(), lower);
}

} // namespace ru_dictionary
