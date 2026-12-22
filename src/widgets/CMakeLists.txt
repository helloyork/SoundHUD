# What floats on top of everything and only shows something. widget.h is what a type of widget has to know.
add_library(soundhud_widgets STATIC
    # Which there are and where; no window needed.
    places.cpp kept.cpp
    # How they look, apart from what they show: kept as presets, and passed on as text.
    style.cpp presets.cpp
    # What can be behind one, and the colours of that; no window needed but for cover_tones.cpp, which unpacks covers.
    background.cpp backdrop.cpp cover_tones.cpp pixel_sheet.cpp
    # What several types have: their colours, and the lines on their settings cards.
    inks.cpp mixture.cpp ink_lines.cpp setting_lines.cpp card_settings.cpp preset_line.cpp
    # What all widgets have that show a sound: how loud it is, the moment they show, painting; whom they listen to.
    level.cpp playhead.cpp strips.cpp sound_settings.cpp sound_view.cpp sound_widget.cpp
    # The waveform: from sound to heights to pixels, all of it without Windows, and the same on the screen.
    wave.cpp wave_picture.cpp wave_settings.cpp wave_miniature.cpp waveform.cpp
    # The spectrum, the oscilloscope and the level meter, in the same way.
    spectrum.cpp spectrum_picture.cpp cells_picture.cpp halo_picture.cpp spectrum_widget.cpp scope.cpp scope_picture.cpp scope_widget.cpp meter.cpp meter_view.cpp meter_widget.cpp
    # What is left of the timers.
    outlines.cpp countdown.cpp
    # Whether others can hear the microphone.
    microphone.cpp
    # What plays, and where it is heard.
    media_widget.cpp output_widget.cpp
    # All of them on the screen: in windows of their own, and on the overlay to be moved and set up.
    outside.cpp frame.cpp pages.cpp card.cpp host.cpp panel.cpp)
target_link_libraries(soundhud_widgets PUBLIC soundhud_core soundhud_audio soundhud_ui soundhud_overlay soundhud_features)
