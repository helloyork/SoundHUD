# The programs that play media, through the Windows Runtime. Nothing in here draws.
add_library(soundhud_media STATIC app_name.cpp player.cpp players.cpp)
target_link_libraries(soundhud_media PUBLIC soundhud_core PRIVATE ole32 runtimeobject shell32 version)
