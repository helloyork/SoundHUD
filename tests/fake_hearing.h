// What a microphone hears, made up: who listens gets the sound in `ring`, and the state the test says.
#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "features/hearing.h"

class FakeHearing {
public:
    using Kind = mixbar::audio::CaptureState::Kind;

    explicit FakeHearing(std::function<mixbar::audio::Ticks()> now) : now_(std::move(now)) {}

    mixbar::Hearing Get() {
        return {[this](const mixbar::audio::CaptureSource&, std::function<void()> changed) {
                    this->changed = std::move(changed);
                    return std::make_unique<One>(*this);
                },
                now_};
    }
    void Is(Kind kind) {
        state.kind = kind;
        if (const std::function<void()> tell = changed; tell && ears) tell();
    }
    // It has heard this up to now.
    void Hear(const std::vector<mixbar::audio::Frame>& sound) { ring->Append(now_(), sound.data(), sound.size(), false); }
    void HearTone(float peak, double seconds) {
        std::vector<mixbar::audio::Frame> sound(static_cast<size_t>(seconds * mixbar::audio::kRate));
        for (size_t i = 0; i < sound.size(); ++i) sound[i].left = sound[i].right = i % 48 < 24 ? peak : -peak;
        Hear(sound);
    }

    mixbar::audio::CaptureState state{.kind = Kind::Recording};
    std::shared_ptr<mixbar::audio::Ring> ring = std::make_shared<mixbar::audio::Ring>(8.0, 0);
    std::function<void()> changed;  // of the last one who listens
    int ears = 0;                   // those who do at the moment

private:
    struct One : mixbar::Ear {
        explicit One(FakeHearing& of) : of(of) { ++of.ears; }
        ~One() override { --of.ears; }
        const mixbar::audio::CaptureState& State() const override { return of.state; }
        std::shared_ptr<const mixbar::audio::Ring> Sound() const override { return of.ring; }
        FakeHearing& of;
    };
    const std::function<mixbar::audio::Ticks()> now_;
};
