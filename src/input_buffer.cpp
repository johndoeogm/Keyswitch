#include "input_buffer.h"

void InputBuffer::append(wchar_t c) {
    if (overflowed_) return;
    if (word_.size() >= kMaxWordLength) {
        // Too long to be a normal word: forget the prefix and ignore the rest
        // of this token until the next boundary/reset.
        word_.clear();
        overflowed_ = true;
        return;
    }
    word_.push_back(c);
}

void InputBuffer::backspace() {
    if (overflowed_) return;
    if (!word_.empty()) {
        word_.pop_back();
    } else {
        // Backspacing past the current word removes the separator before the
        // last completed token; that token is no longer under the caret.
        lastWord_.clear();
        lastSeparator_ = 0;
    }
}

void InputBuffer::reset() {
    word_.clear();
    lastWord_.clear();
    lastSeparator_ = 0;
    overflowed_ = false;
}

void InputBuffer::commitBoundary(wchar_t separator) {
    if (!word_.empty()) {
        lastWord_ = word_;
        lastSeparator_ = separator;
    } else {
        lastWord_.clear();
        lastSeparator_ = 0;
    }
    word_.clear();
    overflowed_ = false;
}

void InputBuffer::setLastWord(const std::wstring& word) {
    lastWord_ = word;
    if (lastWord_.empty()) lastSeparator_ = 0;
}
