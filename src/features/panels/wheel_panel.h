// The panel Wheel (`wheel`): the wheel itself, drawn by the code that draws the real one, to be arranged. The button in the
// settings opens it, and the list of all panels.
//
//   a click on a sector          a card with every function beside it: that is what the sector does from now on. A function
//                                that is elsewhere on the wheel is dim there, and the two swap. Below a line, Remove
//   the plus in the middle       the same card with what is not on the wheel yet, as long as there is room for one more
//   a sector dragged on another  the two swap. Let go of anywhere else, or with Esc, nothing has happened
//   Reset on the title bar       the wheel SoundHUD comes with, while this is another one; Undo after that, until something
//                                else is changed or the panel is out of sight
//
// What a sector is called here is its plain name, not what goes on at the moment. All of it holds from the next time the
// wheel opens (features/sectors.h). Nothing runs, and without a view nobody listens to anything.
//
// Each card writes into the log where its lines are, for checks that press them: "wheel card: output 512,300; ...; remove
// 512,480", in pixels from the top left of the window.
#pragma once

#include <memory>

#include "features/scenes.h"
#include "features/sectors.h"
#include "overlay/panel.h"

namespace soundhud {

inline constexpr wchar_t kWheelPanel[] = L"wheel";

std::unique_ptr<Panel> MakeWheelPanel(Services& services, std::shared_ptr<Sectors> sectors, std::shared_ptr<Scenes> scenes);

}  // namespace soundhud
