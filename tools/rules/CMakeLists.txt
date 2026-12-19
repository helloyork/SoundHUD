# Watches and provokes the rules (src/rules) on a real sound stack.
add_executable(rules rules.cpp)
target_include_directories(rules PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(rules PRIVATE soundhud_features soundhud_rules soundhud_media soundhud_audio soundhud_core wheel ole32 user32 winmm)
