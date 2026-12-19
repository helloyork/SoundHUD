# Draws the control panels into PNGs. The sound system behind them is the one the tests make up.
add_executable(panels main.cpp ${PROJECT_SOURCE_DIR}/src/app/keys.cpp)
target_include_directories(panels PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(panels PRIVATE soundhud_overlay soundhud_features soundhud_audio soundhud_media soundhud_ui soundhud_core wheel ole32 user32 shell32)
