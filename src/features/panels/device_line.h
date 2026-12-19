// The line at the bottom of Output devices that belongs to the current one: the format it runs at, with a list of those it
// takes, and whether an app may have it for itself.
//
// Nothing is read while there is no such line. The device is asked what it takes when the list is opened for the first time.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "audio/device_format.h"
#include "audio/devices.h"
#include "features/feature.h"
#include "ui/controls.h"
#include "ui/layout.h"

namespace soundhud {

// "44.1 kHz, 16-bit"
std::wstring FormatWords(const audio::SampleFormat& format);

// What the list offers: the formats the device takes, the lowest first, and in any case the one it runs at, which a driver
// may have set without admitting to it.
struct FormatMenu {
    std::vector<audio::SampleFormat> formats;
    int selected = -1;
};
FormatMenu MenuOf(std::vector<audio::SampleFormat> offered, const audio::SampleFormat& now);

// Side by side, or one above the other where that is too narrow.
class DeviceLine : public ui::View {
public:
    DeviceLine(Services& services, std::shared_ptr<audio::DeviceFormats> formats);
    ~DeviceLine() override;
    // The device it is about; null for none. It can be seen once the device's settings are known.
    void Follow(const audio::OutputDevice* device, const audio::OutputList& all);

    // See device_line.cpp.
    struct Changes;

protected:
    ui::Size OnMeasure(ui::Size available) override;
    void OnLayout() override;

private:
    void Show();
    bool LookUp();
    bool Beside(float width);

    Services& services_;
    const std::shared_ptr<audio::DeviceFormats> formats_;
    ui::DropDown* format_;
    ui::Row* exclusiveRow_;
    ui::Toggle* exclusive_;

    std::wstring id_;
    std::shared_ptr<void> watch_;
    bool known_ = false;
    audio::DeviceSettings settings_;
    std::shared_ptr<Changes> changes_;
    std::vector<audio::SampleFormat> offered_;
    bool asked_ = false, answered_ = false;  // for the formats the device takes
    std::vector<audio::SampleFormat> shown_;  // by the entries of the list
    std::shared_ptr<int> alive_;              // anew for each device
};

}  // namespace soundhud
