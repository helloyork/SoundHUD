# Records with SoundHUD's engine, without SoundHUD, and measures what it recorded.
add_executable(record record.cpp)
target_link_libraries(record PRIVATE soundhud_core soundhud_audio soundhud_features ole32 psapi)
