# Shows which programs are heard and when, as SoundHUD sees it, and what finding out costs.
add_executable(activity activity.cpp)
target_link_libraries(activity PRIVATE soundhud_audio soundhud_core ole32 user32)
