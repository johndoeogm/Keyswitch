cmake_minimum_required(VERSION 3.20)
project(Keyswitch LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(WIN32)
    enable_language(RC)
endif()

set(KS_APP_SOURCES
    src/main.cpp
    src/app.cpp
    src/keyboard_hook.cpp
    src/input_buffer.cpp
    src/layout_detector.cpp
    src/converter.cpp
    src/injector.cpp
    src/layout_switcher.cpp
    src/hotkeys.cpp
    src/rules.cpp
    src/tray_ui.cpp
    src/settings.cpp
    src/settings_ui.cpp
    src/sound.cpp
    src/autostart.cpp
    src/clipboard_safe.cpp
)

add_executable(Keyswitch WIN32 ${KS_APP_SOURCES} Keyswitch.rc)
target_include_directories(Keyswitch PRIVATE src)
target_compile_definitions(Keyswitch PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(Keyswitch PRIVATE user32 kernel32 shell32 advapi32 winmm gdi32)
if(MINGW)
    target_link_options(Keyswitch PRIVATE -municode -static -static-libgcc -static-libstdc++)
endif()

enable_testing()
add_executable(keyswitch_tests
    tests/test_main.cpp
    tests/test_converter.cpp
    tests/test_detector.cpp
    tests/test_rules.cpp
    src/converter.cpp
    src/layout_detector.cpp
    src/rules.cpp
    src/settings.cpp
    src/hotkeys.cpp
    src/input_buffer.cpp
)
target_include_directories(keyswitch_tests PRIVATE src)
target_compile_definitions(keyswitch_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(keyswitch_tests PRIVATE user32 gdi32)
if(MINGW)
    target_link_options(keyswitch_tests PRIVATE -static -static-libgcc -static-libstdc++)
endif()
add_test(NAME keyswitch_tests COMMAND keyswitch_tests)
