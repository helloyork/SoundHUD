# The full-screen layer and the panels on it. The panels themselves are features; panel.h is what they know
# of this directory.
add_library(soundhud_overlay STATIC
    # What goes where; no window needed.
    geometry.cpp layouts.cpp dragger.cpp rail_plan.cpp rail.cpp all_panels.cpp desk.cpp
    overlay.cpp blur.cpp transparency.cpp
    # For checking: panels to try it with, PNGs and measurements.
    samples.cpp check.cpp)
target_link_libraries(soundhud_overlay PUBLIC soundhud_core soundhud_ui wheel PRIVATE dcomp dwmapi powrprof runtimeobject shell32 user32)
