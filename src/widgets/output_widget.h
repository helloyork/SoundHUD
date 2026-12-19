// Output device: where sound comes out, as the sign of the device and its name. The volume joins them for two seconds when it
// changes, or is always there if the user wants that. Muted, the sign is another one and has the colour of what is silenced.
// It follows the default device, whichever that is.
//
// As it stands in state.json, with the colours (inks.h), which are those of the volume: { "style": "bar", "always": false }
#pragma once

#include <functional>
#include <memory>
#include <string>

#include "audio/devices.h"
#include "audio/master_volume.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// Where things go in a room of this size: the name at the right of the sign, or below it in a room that is not much wider than
// it is high; in a small one the sign is alone. As a ring the volume is round the sign, and as a bar it is under the name, or
// under the sign that is alone.
struct OutputPlan {
    ui::Rect sign, name, bar;  // empty: not there
    float type = 0;            // of the name
    bool above = false;        // the sign is over the name, which is centred then
};
OutputPlan PlanOutput(ui::Size room, bool ring);

// The default device as it is shown.
struct OutputNow {
    std::wstring id, name;  // no id: there is none
    audio::DeviceForm form = audio::DeviceForm::Speakers;
    int percent = -1;  // -1: it has no volume that could be changed
    bool muted = false;
    bool operator==(const OutputNow&) const = default;
};
// Tells what it is as soon as that is known, and then each time something about it changes, for as long as what it returns
// is kept.
using WatchOutput = std::function<std::shared_ptr<void>(std::function<void(const OutputNow&)> changed)>;
// `find` is where the default device comes from.
WatchOutput DefaultOutput(std::function<audio::VolumeEndpoint()> find = audio::DefaultVolumeEndpoint);

std::unique_ptr<WidgetType> MakeOutput(WatchOutput watch = DefaultOutput());

}  // namespace soundhud::widgets
