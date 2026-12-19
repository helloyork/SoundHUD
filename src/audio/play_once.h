// Plays a piece of sound once, from memory: what a test of the microphone has just recorded, say.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "audio/ring.h"

namespace soundhud::audio {

// Make it, and destroy it, on the UI thread. Neither waits for anything; destroying it stops the sound within some 50 ms.
class PlayOnce {
public:
    // `sound` is at kRate. `ended` is called on the UI thread when all of it has been heard, with S_OK, or when it cannot be
    // played, with the reason; it may destroy the object, and is not called after that. If the device is unplugged
    // meanwhile, it goes on with the next one. `output`: not the default device but the one with this id.
    PlayOnce(std::vector<Frame> sound, std::function<void(HRESULT)> ended, const std::wstring& output = {});
    ~PlayOnce();
    PlayOnce(const PlayOnce&) = delete;
    PlayOnce& operator=(const PlayOnce&) = delete;

    double Position() const;  // how much of it has been heard, in seconds

    struct Engine;

private:
    std::shared_ptr<Engine> engine_;
};

}  // namespace soundhud::audio
