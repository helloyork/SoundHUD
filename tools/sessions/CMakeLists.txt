# Shows the sessions of every program, and measures what SoundHUD does with them.
add_executable(sessions sessions.cpp)
target_link_libraries(sessions PRIVATE soundhud_audio soundhud_features soundhud_core wheel ole32 user32)
