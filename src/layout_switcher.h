#pragma once

#include "converter.h"

struct HKL__;
typedef HKL__* HKL;
struct HWND__;
typedef HWND__* HWND;

namespace layout_switcher {

HKL currentForegroundHKL();
Lang langOf(HKL hkl);
bool isRu(HKL hkl);
bool isEn(HKL hkl);

// Finds an installed HKL for the language (loads one if needed).
HKL findLayoutFor(Lang lang);

// Requests layout switch in the foreground window.
bool switchToLang(Lang lang);
bool switchToHKL(HKL hkl);
bool switchToInWindow(HWND hwnd, HKL hkl);

} // namespace layout_switcher
