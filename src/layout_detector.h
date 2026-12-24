#pragma once

#include <string>
#include "converter.h"

namespace detector {

enum class Decision { Keep, SwitchToRu, SwitchToEn };

// Pre-initializes the embedded dictionaries (idempotent, thread-safe after
// the first call on the UI thread before the hook is installed).
void warmUp();

// Pure logic: decides whether a just-typed word looks like it was typed in the
// wrong layout. currentLayout is the layout that is active right now.
Decision detect(const std::wstring& word, Lang currentLayout);

// True if the word looks like a real word in the given language
// (dictionary hit or confident heuristic). Used by E2 rule.
bool looksValid(const std::wstring& word, Lang lang);

// True if the word consists only of letters (latin/cyrillic) and is non-empty.
bool isLetterWord(const std::wstring& word);

} // namespace detector
