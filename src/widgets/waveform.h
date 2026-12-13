// Waveform: what the computer plays, or one program, as a strip of sound that moves past.
//
// While it runs it listens, and keeps nothing but the last moment; its settings card says to whom. A program is
// listened to by its process, so this looks after what happens when that exits: it waits for the program to play
// again. The sessions are only followed while there is a process to be found.
#pragma once

#include <functional>
#include <memory>

#include "audio/sessions.h"
#include "features/hearing.h"
#include "widgets/widget.h"

namespace mixbar::widgets {

using mixbar::Ear;
using mixbar::Hearing;

// The view reads a little at a time. Two seconds are for when it was held up.
std::unique_ptr<WidgetType> MakeWaveform(std::shared_ptr<audio::Sessions> sessions, Hearing hearing = Hearing::Real(2));

}  // namespace mixbar::widgets
