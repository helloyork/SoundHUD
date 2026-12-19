// Oscilloscope: the last moments of a sound as one curve, held still.
#pragma once

#include <memory>

#include "widgets/scope_picture.h"
#include "widgets/sound_widget.h"

namespace soundhud::widgets {

// As it stands in state.json, with what is in sound_settings.h: { "duration": 20, "lineWidth": 2 }
struct ScopeSettings {
    static constexpr float kLeastLine = 1, kMostLine = 8;  // DIPs

    SoundSettings sound;
    float duration = 20;  // milliseconds, as Scope::SetLength takes them
    float lineWidth = 2;

    bool operator==(const ScopeSettings&) const = default;
};
// The default for what is missing or makes no sense.
ScopeSettings LoadScope(const json::Value& settings);
// Writes them into `settings`. What else is in there stays.
json::Value SaveScope(const ScopeSettings& scope, json::Value settings = json::Value::Object());

class ScopeSound : public MomentFollower {
public:
    using MomentFollower::MomentFollower;
    Scope scope;

protected:
    void Forget() override { scope.Restart(); }
    void Take(int64_t end, double passed, double quiet) override { scope.Follow(*ring, end, passed, quiet * 1000 < scope.kMostLength); }
};

class ScopeView : public PixelView {
public:
    explicit ScopeView(std::shared_ptr<ScopeSound> sound) : PixelView(sound), sound_(std::move(sound)) {}
    // In look.ink, unless there are inks to follow (SetInks).
    void SetLook(const ScopeLook& look) {
        look_ = look;
        SetShade(look.ink);
        Again();
    }

protected:
    bool Rests() const override { return sound_->scope.Flat(); }
    void Render(float scale, const Shade& shade, ui::Pixels& out) override {
        look_.ink = shade;
        picture_.Paint(sound_->scope, look_, scale, out);
    }

private:
    const std::shared_ptr<ScopeSound> sound_;
    ScopeLook look_;
    ScopePicture picture_;
};

std::unique_ptr<WidgetType> MakeScope(std::shared_ptr<audio::Sessions> sessions, Hearing hearing = Hearing::Real(2));

}  // namespace soundhud::widgets
