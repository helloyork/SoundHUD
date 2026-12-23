// The panel Settings (`settings`): how SoundHUD itself is set up, one line for each thing. The gear at the bottom of the rail
// opens it. The first line, Wheel, has a button that opens the panel in which the wheel is arranged (wheel_panel.h). The
// others are kept in settings.json:
//   Panel look              Layers, Glass or Tinted (overlay/background.h, ui/theme.h)
//   Overlay background      Dim or Blur (overlay/background.h). With Glass it is Blur, whatever has been chosen here before:
//                           the line shows that and cannot be used, and with another look the choice is there again
//   Replay buffer length    how many seconds the replay buffer keeps (replay.seconds)
//   Push to talk           the key the microphone is open with (mic.pushToTalk); features/microphone.h does the rest. Not
//                          the volume keys: after one of them the line says so and goes on asking
//   Language / 语言          Auto, English or 中文 (core/language.h; "language")
//
// On a computer without a discrete GPU (core/gpu.h), Blur is not taken at once: the line asks first, because the blur
// keeps the GPU busy for as long as the overlay is shown. So does Glass, unless there is a blur already. With such a GPU both
// are taken at once, like everything else here. The overlay follows each choice at once, also while it is shown, and so does
// a replay buffer that is recording. Another language is spoken at once too: Services::languageChanged has everything that
// can be seen made again.
//
// While Windows shows no transparency (overlay/transparency.h), Glass and Blur look like something else than what is chosen: a
// line under the choice says why, until there is some again.
//
// It is a panel like the others, and nothing in it runs: there is no Start and nothing is held without a view.
#pragma once

#include <functional>
#include <memory>
#include <string>

#include "features/microphone.h"
#include "features/replay.h"
#include "overlay/background.h"
#include "overlay/panel.h"
#include "overlay/transparency.h"

namespace soundhud {

// What the panel asks of Windows, for tests to answer instead. Empty ones ask Windows.
struct SettingsOutside {
    std::function<bool()> hasDiscreteGpu;            // when Blur or Glass is chosen; DXGI
    std::function<std::wstring()> displayLanguage;   // when Auto is chosen; core/language.h
    std::function<overlay::Transparency()> transparency;  // with each Refresh while Blur or Glass is chosen
};

// `background` is Panels::ChosenBackground(); the panel sets it from settings.json right away. `replay` is the buffer
// that the replay panel runs.
std::unique_ptr<Panel> MakeSettingsPanel(Services& services, overlay::BackgroundChoice& background, std::shared_ptr<Replay> replay,
                                         std::shared_ptr<Microphone> microphone, SettingsOutside outside = {});

}  // namespace soundhud
