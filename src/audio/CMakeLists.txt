# Everything that talks to the Windows audio stack. Nothing in here draws.
add_library(mixbar_audio STATIC background.cpp devices.cpp grouping.cpp master_volume.cpp policy_config.cpp
    programs.cpp sessions.cpp)
target_sources(mixbar_audio PRIVATE activity.cpp levels.cpp)
target_link_libraries(mixbar_audio PUBLIC mixbar_core PRIVATE ole32 version)
# Recording.
target_sources(mixbar_audio PRIVATE capture.cpp ring.cpp streams.cpp wav.cpp)
# The microphone.
target_sources(mixbar_audio PRIVATE bridge.cpp file_recorder.cpp mic_listen.cpp mic_mute.cpp play_once.cpp recorders.cpp)
target_link_libraries(mixbar_audio PRIVATE shell32)
