# One or two files for each feature; features.cpp wires them up.
add_library(soundhud_features STATIC ab.cpp ab_groups.cpp features.cpp media.cpp mute.cpp output.cpp silencer.cpp solo.cpp solo_rules.cpp)
target_sources(soundhud_features PRIVATE
    panels/app_devices.cpp panels/device_line.cpp panels/media_panel.cpp panels/mic_panel.cpp panels/output_panel.cpp panels/volume_panel.cpp panels/volume_rows.cpp)
target_link_libraries(soundhud_features PUBLIC soundhud_core soundhud_audio soundhud_media soundhud_ui wheel)
target_sources(soundhud_features PRIVATE replay.cpp)
# The panels that listen and record.
target_sources(soundhud_features PRIVATE panels/listening.cpp panels/noise_panel.cpp panels/panel_parts.cpp panels/replay_panel.cpp
    panels/time_words.cpp panels/who_panel.cpp)
# Who plays where.
target_sources(soundhud_features PRIVATE panels/path_lines.cpp panels/paths_panel.cpp)
# How SoundHUD itself is set up, and its wheel.
target_sources(soundhud_features PRIVATE panels/settings_panel.cpp panels/wheel_panel.cpp sectors.cpp)
target_link_libraries(soundhud_features PUBLIC soundhud_overlay)
# All of it at once.
target_sources(soundhud_features PRIVATE panels/scenes_panel.cpp scene_rules.cpp scenes.cpp)
# What has an end.
target_sources(soundhud_features PRIVATE panels/timers_panel.cpp timers.cpp timers_system.cpp)
# The microphone.
target_sources(soundhud_features PRIVATE hearing.cpp memo.cpp mic_monitor.cpp mic_test.cpp microphone.cpp push_to_talk.cpp)
# Recordings that go on until they are ended: the life they share, and that of one app.
target_sources(soundhud_features PRIVATE app_recording.cpp app_sound.cpp recording.cpp panels/record_panel.cpp)
# What happens by itself; the rules themselves are a library of their own.
target_sources(soundhud_features PRIVATE panels/rules_panel.cpp)
target_link_libraries(soundhud_features PUBLIC soundhud_rules)
