// What a playback device is set to beyond being the default: the format that everything is mixed in, and whether an app
// may take the device for itself (exclusive mode). Both are kept by Windows, which shows them in the old Sound control
// panel only. Setting either goes through policy_config.h.
#pragma once

#include <windows.h>
#include <mmreg.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace soundhud::audio {

// Whole numbers, as they go to the device.
struct SampleFormat {
    unsigned rate = 0;  // samples a second
    unsigned bits = 0;  // of a sample, those that count
    unsigned room = 0;  // and those it takes up: 24 come in 24 or in 32, as the driver wants it. Nobody chooses by that
    bool operator==(const SampleFormat& o) const { return rate == o.rate && bits == o.bits; }
    bool operator<(const SampleFormat& o) const { return rate != o.rate ? rate < o.rate : bits < o.bits; }
};

struct DeviceSettings {
    SampleFormat format;  // a rate of 0 when Windows does not say
    unsigned channels = 0, speakers = 0;  // how many, and which (dwChannelMask)
    bool exclusive = true;  // an app may take the device for itself
    bool operator==(const DeviceSettings&) const = default;
};

// An interface, so that what is shown and decided can be tested with made-up devices.
class DeviceFormats {
public:
    virtual ~DeviceFormats() = default;
    // What the device is set to: as soon as it has been read, and each time somebody changes it, for as long as the
    // result is kept. UI thread.
    [[nodiscard]] virtual std::shared_ptr<void> Watch(const std::wstring& id, std::function<void(const DeviceSettings&)> changed) = 0;
    // See the functions below. All three block, and are called from Run's work only.
    virtual std::vector<SampleFormat> Offered(const std::wstring& id) = 0;
    virtual bool SetFormat(const std::wstring& id, const SampleFormat& format, DeviceSettings* now) = 0;
    virtual bool SetExclusive(const std::wstring& id, bool allowed, DeviceSettings* now) = 0;
    virtual void Run(std::function<void()> work) = 0;
};
std::shared_ptr<DeviceFormats> WindowsFormats();

// ---- what it is made of, for tests and tools. COM must be initialised.

std::optional<DeviceSettings> ReadDeviceSettings(const std::wstring& id);

// The formats the device takes with the channels it has now, the lowest rate first. Asks its driver some twenty
// questions, which takes a few milliseconds and does not touch what plays. `driverOnly` leaves out the audio engine, which
// may refuse to say while the device is not for exclusive use.
std::vector<SampleFormat> OfferedFormats(const std::wstring& id, bool driverOnly = false);

// Both return whether the device has what was asked for, going by what is read back, which is in `now`. The sound on the
// device stops for a moment when the format changes.
bool SetDeviceFormat(const std::wstring& id, const SampleFormat& format, DeviceSettings* now);
bool SetExclusiveUse(const std::wstring& id, bool allowed, DeviceSettings* now);

// The rates and bits there are to offer, of those that `takes` says yes to. `room` is the one the device uses now where
// there are two ways for 24 bits: it is asked about first.
std::vector<SampleFormat> FormatsTaken(const std::function<bool(const SampleFormat&)>& takes, unsigned room);
// From and to what Windows keeps. Leaves `exclusive` alone.
bool ParseFormat(const void* data, size_t size, DeviceSettings* out);
WAVEFORMATEXTENSIBLE MakeFormat(const DeviceSettings& settings);
WAVEFORMATEXTENSIBLE MakeMixFormat(const DeviceSettings& settings);

}  // namespace soundhud::audio
