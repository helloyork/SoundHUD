# Every *_tests.cpp in this directory. Tests run on machines with no sound card and no desktop.
file(GLOB test_sources CONFIGURE_DEPENDS *_tests.cpp)
add_executable(soundhud_tests main.cpp ${test_sources})
# What the program says by itself, which is in no library.
target_sources(soundhud_tests PRIVATE ${PROJECT_SOURCE_DIR}/src/app/hotkeys.cpp ${PROJECT_SOURCE_DIR}/src/app/keys.cpp
    ${PROJECT_SOURCE_DIR}/src/app/words.cpp)
target_link_libraries(soundhud_tests PRIVATE wheel soundhud_core soundhud_audio soundhud_ui soundhud_overlay soundhud_features)
target_link_libraries(soundhud_tests PRIVATE soundhud_widgets soundhud_setup shell32 dwrite d2d1)
target_compile_definitions(soundhud_tests PRIVATE SOUNDHUD_SOURCE=L"${PROJECT_SOURCE_DIR}/src")  # looked through for signs
add_test(NAME soundhud_tests COMMAND soundhud_tests)
