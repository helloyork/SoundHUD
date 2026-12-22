# Draws the widgets into pictures, and measures what drawing them costs. The programs on the settings card are made up, as
# in the tests.
add_executable(widgets widgets.cpp screens.cpp visuals.cpp playing.cpp backgrounds.cpp ${PROJECT_SOURCE_DIR}/src/app/keys.cpp)
target_include_directories(widgets PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(widgets PRIVATE soundhud_widgets soundhud_features soundhud_overlay soundhud_ui soundhud_audio soundhud_core ole32 user32)
