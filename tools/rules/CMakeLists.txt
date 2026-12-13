# Watches and provokes the rules (src/rules) on a real sound stack.
add_executable(rules rules.cpp)
target_include_directories(rules PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(rules PRIVATE mixbar_features mixbar_rules mixbar_media mixbar_audio mixbar_core wheel ole32 user32 winmm)
