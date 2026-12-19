// Hearing the microphone live: what a recording device hears comes out of an output device at once, for as long as a
// MicListen exists.
//
// "At once" is as soon as Windows allows without taking a device for oneself: the devices work in pieces of 10 ms
// or, where their drivers can, of 5 (they could do less, but then everything else that plays would break up sooner on a
// busy computer). From the microphone to the output that is some 30 ms, or less. It stays the same however long it
// lasts: see bridge.h.
//
// It goes on by itself when another device becomes the default, one is unplugged or its format changes. A muted
// microphone is silence. Windows shows its sign for the use of the microphone meanwhile. Through loudspeakers the
// microphone hears itself and can begin to howl: that is for the caller to prevent, with SetVolume.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>

namespace soundhud::audio {

struct ListenState {
    enum class Kind {
        Starting,
        Running,
        NoMicrophone,     // there is none, or not the one asked for
        NoPermission,     // Windows' privacy settings keep the microphone from desktop apps
        MicrophoneInUse,  // another program has it for itself
        NoOutput,
        OutputInUse,
        Failed,           // for the reason in `error`. Tried again, as with all the others
    } kind = Kind::Starting;
    HRESULT error = S_OK;
    std::wstring microphone, output;  // the ids of the devices in use
    bool operator==(const ListenState&) const = default;
};

// Make it, and destroy it, on the UI thread. Neither waits for anything; the sound fades out within some 30 ms after that.
class MicListen {
public:
    // The recording device with this id, or whichever is the default when it is empty; and likewise the output.
    // `changed` is called on the UI thread when State has changed; it may destroy the object.
    explicit MicListen(std::function<void()> changed = {}, const std::wstring& microphone = {}, const std::wstring& output = {});
    ~MicListen();
    MicListen(const MicListen&) = delete;
    MicListen& operator=(const MicListen&) = delete;

    const ListenState& State() const;
    // How loud it is played, 0 to 1; 1 at first. Changes take 30 ms, so any number of them make no noise.
    void SetVolume(float volume);

    // From the microphone to the ear, in seconds, as far as Windows and the devices' drivers know: what wires, or the radio of a
    // headset, take comes on top. 0 while there is silence.
    double Delay() const;
    // How often the sound had to be interrupted or shortened since it began, because a device stood still.
    int Breaks() const;

    struct Engine;

private:
    std::shared_ptr<Engine> engine_;
};

}  // namespace soundhud::audio
