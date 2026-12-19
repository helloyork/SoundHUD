# SoundHUDSetup.exe: the installer, which carries soundhud.exe inside it and stays as the uninstaller.

# What installs and what it shows; the tests take this too.
add_library(soundhud_setup STATIC install.cpp machine.cpp setup_view.cpp)
target_include_directories(soundhud_setup PRIVATE ${PROJECT_SOURCE_DIR}/tools)  # mark.h, which the icons are drawn from
target_link_libraries(soundhud_setup PUBLIC soundhud_ui soundhud_core PRIVATE advapi32 ole32 shell32)

# The soundhud.exe of the same build goes in as a resource. The resource compiler is given its path in a file of its own
# for each configuration.
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/carried/$<CONFIG>/carried.rc
     CONTENT "101 RCDATA \"$<TARGET_FILE:soundhud>\"\n")

add_executable(SoundHUDSetup WIN32
    main.cpp
    ${PROJECT_SOURCE_DIR}/res/setup.rc
    ${PROJECT_SOURCE_DIR}/res/soundhud.manifest)
target_include_directories(SoundHUDSetup PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/carried/$<CONFIG> ${PROJECT_SOURCE_DIR}/res)
target_link_libraries(SoundHUDSetup PRIVATE soundhud_setup soundhud_ui soundhud_core shell32 ole32 user32)
add_dependencies(SoundHUDSetup soundhud)
# The DLLs it imports come from System32 only, never from the folder it was downloaded to, where it also runs
# elevated (LOAD_LIBRARY_SEARCH_SYSTEM32).
target_link_options(SoundHUDSetup PRIVATE /DEPENDENTLOADFLAG:0x800)
