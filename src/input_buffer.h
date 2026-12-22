#pragma once

#include <string>

// RAM-only buffer of the word currently being typed. Never persisted.
class InputBuffer {
public:
    static constexpr size_t kMaxWordLength = 128;

    void append(wchar_t c);
    void backspace();
    void reset();

    const std::wstring& word() const { return word_; }
    bool empty() const { return word_.empty(); }
    size_t size() const { return word_.size(); }

private:
    std::wstring word_;
    bool overflowed_ = false;
};

