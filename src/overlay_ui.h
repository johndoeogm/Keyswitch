#pragma once

#include <string>

namespace overlay_ui {

void init(void* hInstance);
// Shows or updates the overlay message in the bottom-right corner of the screen.
// The message is kept in RAM only and hidden automatically after 10 seconds.
void show(const std::wstring& text);
void hide();
void cleanup();

} // namespace overlay_ui
