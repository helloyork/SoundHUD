# Drawing, windows and controls shared by the overlay, the widgets and the notice card.
add_library(soundhud_ui STATIC
    # What is shown and how it answers the pointer; no window needed.
    oklab.cpp theme.cpp text.cpp pixels.cpp view.cpp scene.cpp layout.cpp scroll.cpp controls.cpp picture.cpp grip.cpp panel_frame.cpp
    key_picker.cpp
    # Drawing and composition.
    device.cpp canvas.cpp ring.cpp window.cpp
    notice_card.cpp
    # Grounds made of colours, those of a cover among them.
    backdrop.cpp cover_tones.cpp pixel_sheet.cpp
    # For checking: PNGs and measurements.
    offscreen.cpp gallery.cpp notice_check.cpp)
target_link_libraries(soundhud_ui
    PUBLIC soundhud_core
    PRIVATE wheel d3d11 dxgi d2d1 dwrite dcomp dwmapi shcore dxguid windowscodecs advapi32 user32 gdi32 shell32 ole32)
