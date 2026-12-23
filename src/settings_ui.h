#pragma once

#include <functional>
#include "settings.h"

struct HWND__;
typedef HWND__* HWND;

// Shows the modal settings window. `onApply` is called on "Применить" and
// "ОК" with the edited settings. Returns true if onApply was called at least once.
bool showSettingsDialog(void* hInstance, HWND owner, const Settings& current,
                        const std::function<void(const Settings&)>& onApply);

// Closes the settings window if it is currently open (used on app shutdown).
void closeSettingsDialog();
