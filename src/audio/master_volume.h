// The default playback device's master volume, as the system volume flyout shows it; and the level of a microphone,
// which Windows calls its volume as well.
//
// Bound only while something is looking at it (the wheel's centre while the wheel is open, the volume panel
// while it can be seen) and released afterwards, so nothing is held between uses.
#pragma once

#include <endpointvolume.h>
#include <wrl/client.h>

#include <functional>
#include <memory>
#include <string>

#include "audio/devices.h"

namespace soundhud::audio {

// A device as its volume is concerned. No volume: there is no device.
struct VolumeEndpoint {
    Microsoft::WRL::ComPtr<IAudioEndpointVolume> volume;
    std::wstring name;
    DeviceForm form = DeviceForm::Other;
    std::wstring shortName;  // see OutputName in devices.h; empty: the same
    std::wstring id;         // what Device::id is
};

// The default one. Takes milliseconds; COM must be initialised.
VolumeEndpoint DefaultVolumeEndpoint();
// The recording device with this id, or the default one when it is empty. Likewise.
VolumeEndpoint InputVolumeEndpoint(const std::wstring& id);

// What the volumes of playback and of recording devices have in common. UI thread only. A SoundHUD that runs for a check
// cannot change them (core/reach.h), except those of microphones it was told to use.
class DeviceVolume {
public:
    ~DeviceVolume() { Release(); }
    DeviceVolume(const DeviceVolume&) = delete;
    DeviceVolume& operator=(const DeviceVolume&) = delete;

    // Starts following the device and returns at once. `changed` is called on the UI thread when
    // the device has been found (or found missing), and from then on whenever its volume or mute is
    // changed by anyone else, another object like this included, or another device becomes the default; until
    // Release.
    void Watch(std::function<void()> changed);
    // Binds to the default device here and now and does not follow it. False if there is none.
    bool Acquire();
    void Release();

    bool Known() const { return known_; }  // whether the answers below mean anything yet
    bool Ok() const { return endpoint_.volume != nullptr; }

    const std::wstring& DeviceId() const { return endpoint_.id; }
    const std::wstring& DeviceName() const { return endpoint_.name; }
    const std::wstring& ShortDeviceName() const { return endpoint_.shortName.empty() ? endpoint_.name : endpoint_.shortName; }
    DeviceForm Form() const { return endpoint_.form; }
    int Percent() const;  // 0-100, or -1 when unbound
    bool Muted() const;
    // Whether the device takes a volume at all. Some microphones stay as loud as they are.
    bool Adjustable() const;

    // Moves the volume by whole percents (the scale the system flyout shows), clamped to 0-100.
    // Turning an output up from mute unmutes it, as the flyout does. A muted microphone stays muted.
    bool Step(int percents);
    // The same, to a percentage.
    bool Set(int percent);
    bool SetMuted(bool muted);

protected:
    // `find` is where the endpoint comes from.
    DeviceVolume(EDataFlow flow, std::function<VolumeEndpoint()> find) : flow_(flow), find_(std::move(find)) {}

private:
    struct Follower;
    static GUID NewContext();
    void Bind(VolumeEndpoint endpoint);
    bool MayChange(const wchar_t* output, const wchar_t* input) const;

    const EDataFlow flow_;
    std::function<VolumeEndpoint()> find_;
    const GUID context_ = NewContext();  // marks our own changes in the notifications that every change causes
    std::shared_ptr<Follower> follower_;
    VolumeEndpoint endpoint_;
    bool known_ = false;
};

// The default playback device's.
class MasterVolume : public DeviceVolume {
public:
    // Tests give their own `find`.
    explicit MasterVolume(std::function<VolumeEndpoint()> find = DefaultVolumeEndpoint) : DeviceVolume(eRender, std::move(find)) {}
};

// A recording device's: how loud it is in everything that records it. Of the default one, or of the one with this id,
// for which it waits while it is not there. To mute the microphone for everybody use mic_mute.h: programs may record
// from another device than this one.
class InputVolume : public DeviceVolume {
public:
    explicit InputVolume(const std::wstring& id = {}) : DeviceVolume(eCapture, [id] { return InputVolumeEndpoint(id); }) {}
    // For tests.
    explicit InputVolume(std::function<VolumeEndpoint()> find) : DeviceVolume(eCapture, std::move(find)) {}
};

}  // namespace soundhud::audio
