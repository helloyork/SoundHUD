// The microphone panel: whether others can hear me, how loud, and who is listening.
//
// The level opens the microphone, for which Windows shows its sign. So it is there only while the panel can be seen, and not
// while the microphone is muted. Listen goes on while the overlay is away, until the panel is closed.
#pragma once

#include <functional>
#include <memory>

#include "audio/master_volume.h"
#include "audio/recorders.h"
#include "features/hearing.h"
#include "features/mic_monitor.h"
#include "features/mic_test.h"
#include "features/microphone.h"
#include "overlay/panel.h"

namespace soundhud {

// What it hears, changes and shows besides the Microphone itself, so that a test can make it up.
struct MicPanelOutside {
    Hearing hearing;
    std::function<audio::VolumeEndpoint()> volume;  // of the default recording device
    MicMonitor::Parts monitor;
    std::shared_ptr<audio::Recorders> recorders;

    static MicPanelOutside Real();
};

std::unique_ptr<Panel> MakeMicPanel(Services& services, MicrophoneParts microphone, std::shared_ptr<MicTest> test,
                                    MicPanelOutside outside = MicPanelOutside::Real());

}  // namespace soundhud
