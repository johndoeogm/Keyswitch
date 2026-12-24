#pragma once

#include <cstddef>
#include <string>

namespace ru_dictionary {

// Loads the embedded RCDATA dictionary IDR_DICT_RU from the given module.
// Safe to call with nullptr or when the resource is missing/empty.
void init(void* hInstance);

// Clears all loaded words.
void reset();

bool isLoaded();
size_t size();

// Looks up a word; the input is lowercased with uc::toLower.
bool contains(const std::wstring& word);

// Decodes a UTF-8 word list (one word per line) and replaces the current set.
// Returns false (and leaves the dictionary unloaded) if no valid words exist.
// Exposed so unit tests can exercise decoding without a Win32 resource.
bool loadFromUtf8(const char* data, size_t size);

} // namespace ru_dictionary
