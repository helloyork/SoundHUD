# SoundHUD itself. Each directory lists its own sources, so that work in one does not touch another.
add_subdirectory(core)
add_subdirectory(audio)
add_subdirectory(media)
add_subdirectory(ui)
add_subdirectory(overlay)
add_subdirectory(rules)
add_subdirectory(features)
add_subdirectory(widgets)

add_executable(soundhud WIN32
    app/main.cpp
    app/hotkeys.cpp
    app/keys.cpp
    app/key_check.cpp
    app/tray.cpp
    app/words.cpp
    ${PROJECT_SOURCE_DIR}/res/soundhud.rc
    ${PROJECT_SOURCE_DIR}/res/soundhud.manifest)
target_link_libraries(soundhud PRIVATE wheel soundhud_core soundhud_audio soundhud_ui soundhud_overlay soundhud_features soundhud_widgets
    d2d1 dwrite imm32 shell32 user32 gdi32)
target_include_directories(soundhud PRIVATE ${PROJECT_SOURCE_DIR}/res)  # for the icon
# The DLLs it imports come from System32 as well as those it loads later (see wWinMain): LOAD_LIBRARY_SEARCH_SYSTEM32.
target_link_options(soundhud PRIVATE /DEPENDENTLOADFLAG:0x800)

# The installer, which carries the soundhud.exe above.
add_subdirectory(setup)
