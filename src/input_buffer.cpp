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
    if (!word_.empty()) word_.pop_back();
}

void InputBuffer::reset() {
    word_.clear();
    overflowed_ = false;
}
