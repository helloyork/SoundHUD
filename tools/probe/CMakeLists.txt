# Runs SoundHUD's device and media engines from the command line, without SoundHUD.
add_executable(probe main.cpp)
target_link_libraries(probe PRIVATE soundhud_core soundhud_audio soundhud_media ole32 psapi)
