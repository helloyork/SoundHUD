// The widgets on the overlay and off it, as pictures: the real overlay and the real widgets, without a window. Each of
// these returns false when a picture could not be made.
#pragma once

#include <memory>
#include <string>

#include "audio/ring.h"

// Whole screens: the panel, two waveforms that show this sound, which is complete, as it is `now`, and the settings of one.
bool DrawScreens(const std::wstring& folder, const std::shared_ptr<const soundhud::audio::Ring>& sound, soundhud::audio::Ticks now);
// The panel in all its states on one sheet, and the settings card on another.
bool DrawPanels(const std::wstring& folder, const std::shared_ptr<const soundhud::audio::Ring>& sound, soundhud::audio::Ticks now);
bool DrawCards(const std::wstring& folder);
// presets-<dpi>.png: the presets wherever they are to be seen, and how round a background can be. pages-<dpi>.png: the card of
// every type on every one of its pages, first in English and then in Chinese.
bool DrawPresets(const std::wstring& folder);
// The countdown in every state it can be in, on a dark picture, a white one, a busy one and the backdrop.
bool DrawCountdowns(const std::wstring& folder);
// And the microphone.
bool DrawMicrophones(const std::wstring& folder);
// visuals-<dpi>.png: the spectrum, the oscilloscope and the level meter in every style, large and small, on dark and on white;
// and visuals-frames-*.png: ten pictures in a row of a tone, of noise and of something like music.
bool DrawVisuals(const std::wstring& folder);
// media-<dpi>.png and output-<dpi>.png: what is playing and the output device in every state and shape, on all of those.
bool DrawPlaying(const std::wstring& folder);
// The backgrounds. backgrounds-<ground>-<dpi>.png: every type on every one of them, on black, on white, on a page of text and
// on a picture. background-states-<dpi>.png: every style of the spectrum on each of them, and what is muted, paused and spoken
// into. colours-<dpi>.png: those that are made of the widget's colours, and the light one, with all kinds of colours.
// covers-<dpi>.png: what is made of covers, made-up ones, and those in the folder `covers` if it is not empty.
// background-frames.png: ten pictures in a row of one going over into another.
bool DrawBackgrounds(const std::wstring& folder, const std::wstring& covers);
// inks-<dpi>.png: the page of the colours, with the spots and with the strips, first in English and then in Chinese.
bool DrawInks(const std::wstring& folder);
// across-<ground>-<dpi>.png: a gradient that goes across in every type and style, on every background, on black, on white and on
// a page of text.
bool DrawAcross(const std::wstring& folder);
// across-frames.png: ten pictures in a row of music with one.
bool DrawFramesAcross(const std::wstring& folder);
// Prints how long a picture of a widget takes that moves, on each background, painted in the way the windows are.
bool MeasureBackgrounds();
// What the two of DrawPlaying cost in windows of their own: while something plays, paused, while the volume changes, and hidden.
bool MeasurePlaying(const std::wstring& file);
