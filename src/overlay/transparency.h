// Whether Windows shows anything transparent at the moment, and if not, why.
//
// Two of its settings take that away: "Transparency effects" switched off, and the energy saver while it is on, which older ones
// call battery saver. DWM takes the call for a blur (blur.h) all the same then and says nothing, but Windows 11 paints black where
// it would blur, over the whole screen (seen on 26200, with either). Windows 10 (19045) goes on blurring with the effects off; there
// is no blur then all the same, for whoever has switched them off does not want one.
//
// The effects are asked about, which takes about 2 ms the first time and a hundredth of that later, and every window is told when
// they change (WM_SETTINGCHANGE). With the energy saver they stay as they were and no window is told: only who has registered for
// the power setting hears of it. So that is done while somebody needs to know, and not a moment longer; nothing is ever polled.
//
// UI thread only.
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>

namespace soundhud::overlay {

enum class Transparency { Shown, EffectsOff, EnergySaver };

// The power setting there is now, and the one before it, which knows nothing but a battery saver: where there are both, that one
// stays off when the saver is switched on without a battery. 0 is off in either.
enum class Saver : size_t { Energy, Battery };

// What is asked of Windows, for tests to answer instead. Empty ones ask Windows.
struct TransparencyOutside {
    std::function<bool()> effectsOn;
    // Calls `told` with the value of this setting and then with each new one, from any thread, until what it returns has been
    // called. An empty one if Windows would not.
    std::function<std::function<void()>(Saver saver, std::function<void(uint32_t)> told)> listen;
    // Windows says the first value on another thread, a tenth of a millisecond after it was asked and 12 ms on a busy computer.
    // This is how long Start waits for it. A Windows that has no such setting takes the question and never says anything.
    std::chrono::milliseconds wait{30};
};

class TransparencyWatch {
public:
    explicit TransparencyWatch(TransparencyOutside outside = {});
    ~TransparencyWatch();
    TransparencyWatch(const TransparencyWatch&) = delete;
    TransparencyWatch& operator=(const TransparencyWatch&) = delete;

    // From now until Stop it hears of the energy saver, and calls `onChanged` when that has come on or gone off. What there is
    // already is known when this returns. Again before Stop: nothing happens.
    void Start(std::function<void()> onChanged);
    void Stop();

    // If both hold, the effects: they stay off when the energy saver has gone. The energy saver is as it was last heard of, so ask
    // between Start and Stop.
    Transparency Now() const;

private:
    struct Heard;
    void Hear();
    bool SaverOn() const;

    TransparencyOutside outside_;
    std::shared_ptr<Heard> heard_;  // while it listens
    std::array<std::function<void()>, 2> ends_;
    std::array<bool, 2> silent_{};  // Windows did not say anything about it in time: not waited for again
    std::function<void()> onChanged_;
    bool saverOn_ = false;
};

// The one that asks Windows, for the overlay and whoever says what it looks like.
TransparencyWatch& WindowsTransparency();

}  // namespace soundhud::overlay
