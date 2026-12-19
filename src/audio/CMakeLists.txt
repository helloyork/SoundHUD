# Everything that talks to the Windows audio stack. Nothing in here draws.
add_library(soundhud_audio STATIC background.cpp devices.cpp grouping.cpp master_volume.cpp policy_config.cpp
    programs.cpp sessions.cpp)
target_sources(soundhud_audio PRIVATE activity.cpp levels.cpp)
target_link_libraries(soundhud_audio PUBLIC soundhud_core PRIVATE ole32 version)
# What Windows keeps for an app and for a device.
target_sources(soundhud_audio PRIVATE app_routes.cpp bluetooth.cpp device_format.cpp)
target_link_libraries(soundhud_audio PRIVATE runtimeobject user32)
# Recording.
target_sources(soundhud_audio PRIVATE capture.cpp ring.cpp streams.cpp wav.cpp)
# The microphone.
target_sources(soundhud_audio PRIVATE bridge.cpp file_recorder.cpp mic_listen.cpp mic_mute.cpp play_once.cpp recorders.cpp)
target_link_libraries(soundhud_audio PRIVATE shell32)
