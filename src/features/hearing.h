// Listening to a source (audio/capture.h) through something that a test can make up.
#pragma once

#include <functional>
#include <memory>

#include "audio/capture.h"

namespace soundhud {

// Somebody who listens: audio::Capture, except in tests.
class Ear {
public:
    virtual ~Ear() = default;
    virtual const audio::CaptureState& State() const = 0;
    virtual std::shared_ptr<const audio::Ring> Sound() const = 0;
};

struct Hearing {
    // `changed` is called on the UI thread when the State is another one, and may destroy the Ear.
    std::function<std::unique_ptr<Ear>(const audio::CaptureSource& source, std::function<void()> changed)> listen;
    std::function<audio::Ticks()> now;

    // The last `seconds` can be looked at.
    static Hearing Real(double seconds);
};

}  // namespace soundhud
