// A widget that shows a sound, in a window that is not there, with a sound card that is not there either.
#pragma once

#include <cmath>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "fake_sessions.h"
#include "features/hearing.h"
#include "ui_stage.h"
#include "widgets/widget.h"

namespace soundhud {

inline constexpr audio::Ticks kRoomStart = 1'000'000'000;

// A sound card that plays a tone, or silence, to everybody who listens.
struct SoundRoom {
    struct OneEar : Ear {
        OneEar(SoundRoom& room, const audio::CaptureSource& source, std::function<void()> changed)
            : room(room), source(source), changed(std::move(changed)), ring(std::make_shared<audio::Ring>(2, kRoomStart)) {
            state.kind = audio::CaptureState::Kind::Recording;
            room.ears.push_back(this);
        }
        ~OneEar() override { std::erase(room.ears, this); }
        const audio::CaptureState& State() const override { return state; }
        std::shared_ptr<const audio::Ring> Sound() const override { return ring; }

        SoundRoom& room;
        const audio::CaptureSource source;
        const std::function<void()> changed;
        const std::shared_ptr<audio::Ring> ring;
        audio::CaptureState state;
        int64_t written = 0;
    };

    std::shared_ptr<FakeSessions> sessions = std::make_shared<FakeSessions>();
    std::vector<OneEar*> ears;
    int opened = 0;
    ui::Stage stage;
    const double began = stage.time;
    bool playing = true;
    std::unique_ptr<widgets::WidgetType> type;

    using Maker = std::unique_ptr<widgets::WidgetType>(std::shared_ptr<audio::Sessions>, Hearing);
    explicit SoundRoom(Maker* make) {
        type = make(sessions, {[this](const audio::CaptureSource& source, std::function<void()> changed) -> std::unique_ptr<Ear> {
                                   ++opened;
                                   return std::make_unique<OneEar>(*this, source, std::move(changed));
                               },
                               [this] { return Now(); }});
    }
    audio::Ticks Now() {
        const audio::Ticks now = kRoomStart + std::llround((stage.time - began) * audio::kSecond);
        for (OneEar* ear : ears) {
            std::vector<audio::Frame> piece(audio::kRate / 100);
            for (;;) {
                const audio::Ticks at = kRoomStart + ear->written * audio::kSecond / audio::kRate;
                if (at + audio::kSecond / 100 > now) break;
                for (size_t i = 0; i < piece.size(); ++i) {
                    const float v = playing ? 0.3f * std::sin(static_cast<float>(ear->written + i) * 0.1f) : 0;
                    piece[i] = {v, v};
                }
                ear->ring->Append(at, piece.data(), piece.size(), false);
                ear->written += static_cast<int64_t>(piece.size());
            }
        }
        return now;
    }
    void Change(OneEar& ear, audio::CaptureState state) {
        ear.state = state;
        const auto changed = ear.changed;
        changed();
    }
};

// Everything of this kind in a tree, from the top.
template <class T>
void Collect(ui::View& in, std::vector<T*>* all) {
    if (auto* t = dynamic_cast<T*>(&in)) all->push_back(t);
    for (const auto& c : in.Children()) Collect(*c, all);
}
template <class T>
std::vector<T*> All(ui::View& in) {
    std::vector<T*> all;
    Collect(in, &all);
    return all;
}

}  // namespace soundhud
