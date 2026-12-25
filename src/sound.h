#pragma once

namespace sound {
void init(void* hInstance);
// Plays the embedded soft click asynchronously (no-op if sound disabled).
void play();
// Plays the embedded soft typo trill asynchronously (no-op if unavailable).
void playTypo();
// Plays the embedded short two-note "не-а" skip signal asynchronously.
void playSkip();
}
