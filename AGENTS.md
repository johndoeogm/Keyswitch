# AGENTS.md

## Repository status
- `D:\Programs\Keyswitch` contains the complete Win32 project (C++20, CMake/MinGW) as of 2026-12-23; git repository initialized with committed sources.
- `.gitignore` excludes `build*/`, `*.user`, `*.pdb`, `Keyswitch.ini` (never commit the local settings file or build output).

## Environment (verified 2026-12-23)
All build tools are installed in `D:\Programs` (portable, no `C:\Program Files`).

- CMake: `D:\Programs\CMake\bin\cmake.exe` (junction to `D:\Programs\cmake-4.5.2-windows-x86_64`) — `cmake version 4.5.2`
- MinGW-w64 (WinLibs, UCRT, posix-seh): `D:\Programs\mingw64\`
  - `D:\Programs\mingw64\bin\g++.exe` — GCC 16.2.0 (x86_64-ucrt-posix-seh, Brecht Sanders r3)
  - `D:\Programs\mingw64\bin\windres.exe` — Binutils 2.47
  - `D:\Programs\mingw64\bin\mingw32-make.exe` — GNU Make 4.4.1
  - `D:\Programs\mingw64\bin\ninja.exe` — Ninja 1.13.2
  - `D:\Programs\mingw64\bin\objdump.exe` — Binutils 2.47

## Build commands (verified)
Use MinGW from `D:\Programs`. Ninja is the default.

```powershell
$env:PATH = "D:\Programs\mingw64\bin;D:\Programs\CMake\bin;$env:PATH"
cmake -S . -B build -G "Ninja" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Outputs: `build\Keyswitch_1.002_portable.exe` (~3.17 MB, GUI subsystem, static MinGW runtime), `build\keyswitch_tests.exe`, and `build\Keyswitch_Setup_1.002.exe` (64-bit installer with embedded app, `requireAdministrator` manifest, custom uninstaller registered in `HKLM\...\Uninstall\Keyswitch`). Version comes from `KS_VERSION` in `CMakeLists.txt` (format `X.XXX`, current `1.002`); suffix `_<version>_portable` is applied to the portable app (setup uses `Keyswitch_Setup_<version>`), and the app version is shown in the settings window left of OK. Bump rules are documented in `README.md` (`Версионирование`).

Alternative (MinGW Makefiles):
```powershell
$env:PATH = "D:\Programs\mingw64\bin;D:\Programs\CMake\bin;$env:PATH"
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

## Tests (verified)
```powershell
.\build\keyswitch_tests.exe
# or
ctest --test-dir build --output-on-failure
```
Last result: `16 tests, 0 failure(s)`.

## Entrypoints and structure
- `src/main.cpp` — `wWinMain`, single-instance mutex `Local\KeyswitchSingleton`, delegates to `App::run`.
- `src/app.h` / `src/app.cpp` — hidden message window `KeyswitchHiddenWnd`, hotkeys, tray command dispatch, auto-switch/manual conversion/undo handlers, `processHookEvents`, `applySettings`.
- `src/keyboard_hook.*` — `WH_KEYBOARD_LL` + `WH_MOUSE_LL`, ignores injected events with `dwExtraInfo == KEYSWITCH_INJECT_TAG`, buffer reset on click/focus/navigation; emits `HookEvent` (Char/Boundary/ControlBoundary/Reset).
- `src/input_buffer.*`, `src/converter.*`, `src/layout_detector.*`, `src/rules.*` (+ `src/unicode_case.h`), `src/injector.*`, `src/layout_switcher.*` — core logic (RAM only).
- `src/hotkeys.*`, `src/settings.*`, `src/settings_ui.*`, `src/tray_ui.*`, `src/sound.*`, `src/autostart.*`, `src/clipboard_safe.*` — UI/settings/registry/sound/clipboard.
- `src/unicode_case.h` — locale-independent ASCII/Cyrillic case helpers (use `uc::*`, do not use `towlower`/`iswupper` directly for logic).
- `installer/keyswitch_setup.cpp` (+ `KeyswitchSetup.rc.in`, `KeyswitchSetup.manifest`, `no-default-manifest.specs`) — Win32 installer/uninstaller (`KeyswitchSetup.exe`); embeds `Keyswitch.exe` as RCDATA resource 301, installs to Program Files by default, creates Start Menu/desktop shortcuts, autostart, and the Control Panel uninstall registration. `no-default-manifest.specs` suppresses MinGW's default `asInvoker` manifest so only `requireAdministrator` is embedded.
- `Keyswitch.rc` — icon `IDI_APP` (`res/icon.ico`), sound `IDR_SOUND_WAV` (`res/sound.wav`, RCDATA).
- `tests/test_*.cpp` — unit tests using `tests/test_util.h` (registered in `CMakeLists.txt`, run via `add_test`).

## Conventions and invariants
- No MSVC/Visual Studio installed. Toolchain is MinGW-w64 (GCC), C++20, `-municode` + static runtime for `Keyswitch.exe`.
- Keep the project dependency-free: only system Win32 libs `user32`, `kernel32`, `shell32`, `advapi32`, `winmm`, `gdi32`.
- No network APIs/libraries/telemetry (`WinHttp`, `WinInet`, `ws2_32`, `urlmon`, etc. must not appear in sources or imports).
- Never log or persist user text; buffers/undo/clipboard snapshot live in RAM only. Only `Keyswitch.ini` next to the exe (on settings change) and the `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` `Keyswitch` value (on explicit autostart toggle) may be written.
- Injected input must always set `dwExtraInfo = KEYSWITCH_INJECT_TAG`; hooks ignore events carrying the tag.
- Use Unicode W APIs throughout; when in doubt use the safe default (do not touch input).
- Settings file format: ASCII `key=value` lines (`enabled`, `sound`, `autostart`, `hotkey_convert`, `hotkey_undo`); parser ignores unknown keys/comments.
- E2E test harnesses live outside the repo in `D:\TEMP\opencode\kstest` (PowerShell scripts must be saved as UTF-8 with BOM).
