cmake_minimum_required(VERSION 3.20)

# Single source of truth for the application version (X.XXX).
set(KS_VERSION "1.007")
string(REPLACE "." ";" _ks_version_parts "${KS_VERSION}")
list(GET _ks_version_parts 0 _ks_ver_major)
list(GET _ks_version_parts 1 _ks_ver_build)
math(EXPR KS_VERSION_MAJOR_NUM "${_ks_ver_major}")
math(EXPR KS_VERSION_BUILD_NUM "${_ks_ver_build}")
set(KS_VERSION_FILE_SUFFIX "_${KS_VERSION}")
set(KS_APP_EXE_NAME "Keyswitch${KS_VERSION_FILE_SUFFIX}_portable.exe")

project(Keyswitch VERSION ${KS_VERSION_MAJOR_NUM}.${KS_VERSION_BUILD_NUM}.0 LANGUAGES CXX)

configure_file(src/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/version.h @ONLY)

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
    src/ru_dictionary.cpp
    src/typo_corrector.cpp
    src/overlay_ui.cpp
)

add_executable(Keyswitch WIN32 ${KS_APP_SOURCES} Keyswitch.rc)
# Rebuild the application resource when the embedded icon/sound changes.
set_source_files_properties(Keyswitch.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/icon.ico;${CMAKE_CURRENT_SOURCE_DIR}/res/sound.wav;${CMAKE_CURRENT_SOURCE_DIR}/res/typo.wav;${CMAKE_CURRENT_SOURCE_DIR}/res/ru_words.txt")
set_target_properties(Keyswitch PROPERTIES
    OUTPUT_NAME "Keyswitch${KS_VERSION_FILE_SUFFIX}_portable")
target_include_directories(Keyswitch PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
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
    tests/test_typo.cpp
    tests/test_app.cpp
    src/converter.cpp
    src/ru_dictionary.cpp
    src/typo_corrector.cpp
    src/layout_detector.cpp
    src/rules.cpp
    src/settings.cpp
    src/hotkeys.cpp
    src/input_buffer.cpp
    src/app.cpp
    src/keyboard_hook.cpp
    src/injector.cpp
    src/layout_switcher.cpp
    src/tray_ui.cpp
    src/settings_ui.cpp
    src/sound.cpp
    src/autostart.cpp
    src/clipboard_safe.cpp
    src/overlay_ui.cpp
)
target_include_directories(keyswitch_tests PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(keyswitch_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
    KS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(keyswitch_tests PRIVATE user32 shell32 advapi32 winmm gdi32)
if(MINGW)
    target_link_options(keyswitch_tests PRIVATE -static -static-libgcc -static-libstdc++)
endif()
add_test(NAME keyswitch_tests COMMAND keyswitch_tests)

if(WIN32)
    set(SETUP_MANIFEST_ID 1)
    set(KS_APP_EXE_PATH "${CMAKE_CURRENT_BINARY_DIR}/${KS_APP_EXE_NAME}")
    configure_file(installer/KeyswitchSetup.rc.in
                   ${CMAKE_CURRENT_BINARY_DIR}/KeyswitchSetup.rc @ONLY)
    # Rebuild the installer resource when the embedded payload or icons change.
    set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/KeyswitchSetup.rc
        PROPERTIES OBJECT_DEPENDS "${KS_APP_EXE_PATH};${CMAKE_CURRENT_SOURCE_DIR}/res/icon.ico;${CMAKE_CURRENT_SOURCE_DIR}/res/icon_orange.ico")
    add_executable(KeyswitchSetup WIN32
        installer/keyswitch_setup.cpp
        ${CMAKE_CURRENT_BINARY_DIR}/KeyswitchSetup.rc
    )
    set_target_properties(KeyswitchSetup PROPERTIES
        OUTPUT_NAME "Keyswitch_Setup${KS_VERSION_FILE_SUFFIX}")
    add_dependencies(KeyswitchSetup Keyswitch)
    target_include_directories(KeyswitchSetup PRIVATE installer)
    target_compile_definitions(KeyswitchSetup PRIVATE
        UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00 WINVER=0x0A00)
    target_link_libraries(KeyswitchSetup PRIVATE
        user32 kernel32 shell32 advapi32 ole32 uuid comctl32 gdi32 version)
    if(MINGW)
        # MinGW-w64 links its own default-manifest.o; suppress it so that the
        # installer's requireAdministrator manifest is the only one embedded.
        target_link_options(KeyswitchSetup PRIVATE
            -municode -static -static-libgcc -static-libstdc++
            -specs=${CMAKE_CURRENT_SOURCE_DIR}/installer/no-default-manifest.specs)
    endif()
endif()
