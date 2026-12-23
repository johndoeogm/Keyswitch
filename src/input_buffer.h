#pragma once

#include <string>

// RAM-only buffer of the word currently being typed. Never persisted.
class InputBuffer {
public:
    static constexpr size_t kMaxWordLength = 128;

    void append(wchar_t c);
    void backspace();
    void reset();

    // Remembers the last completed token and its trailing separator so manual
    // conversion can still replace it after a space/punctuation.
    void commitBoundary(wchar_t separator);
    void setLastWord(const std::wstring& word);

    const std::wstring& word() const { return word_; }
    bool empty() const { return word_.empty(); }
    size_t size() const { return word_.size(); }

    const std::wstring& lastWord() const { return lastWord_; }
    wchar_t lastSeparator() const { return lastSeparator_; }
    void setLastSeparator(wchar_t separator) { lastSeparator_ = separator; }
    bool hasLastWord() const { return !lastWord_.empty(); }

private:
    std::wstring word_;
    std::wstring lastWord_;
    wchar_t lastSeparator_ = 0;
    bool overflowed_ = false;
};

