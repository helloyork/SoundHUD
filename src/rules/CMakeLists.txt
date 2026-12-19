# What SoundHUD does by itself when something happens: a file for each rule, which decides, and rules.cpp, which listens and acts.
add_library(soundhud_rules STATIC app_sounds.cpp app_volumes.cpp kept_volumes.cpp known_programs.cpp power.cpp program_id.cpp rules.cpp
    unplugged.cpp volume_keys.cpp volume_limit.cpp)
# From features it has interfaces only; the features are built on this.
target_link_libraries(soundhud_rules PUBLIC soundhud_core soundhud_audio soundhud_media soundhud_ui wheel PRIVATE powrprof shell32 shlwapi)
