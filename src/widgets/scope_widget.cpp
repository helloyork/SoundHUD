#include "widgets/scope_widget.h"

#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "core/log.h"
#include "widgets/pixel_miniature.h"
#include "widgets/setting_lines.h"

namespace soundhud::widgets {

ScopeSettings LoadScope(const json::Value& settings) {
    ScopeSettings s;
    s.sound = LoadSound(settings);
    s.duration = Between(settings[L"duration"], s.duration, Scope::kLeastLength, Scope::kMostLength);
    s.lineWidth = Between(settings[L"lineWidth"], s.lineWidth, ScopeSettings::kLeastLine, ScopeSettings::kMostLine);
    return s;
}

json::Value SaveScope(const ScopeSettings& scope, json::Value settings) {
    SaveSound(scope.sound, &settings);
    SaveDirection(scope.sound.inks, &settings);
    settings.Set(L"duration", Rounded(scope.duration));
    settings.Set(L"lineWidth", Rounded(scope.lineWidth));
    return settings;
}

namespace {

constexpr wchar_t kGlyph = 0xE9D2;  // AreaChart: a curve on a pair of axes

class ScopeWidget : public SoundWidget {
public:
    ScopeWidget(const SoundParts& parts, std::shared_ptr<ScopeSound> sound, const json::Value& settings, Ground ground)
        : SoundWidget(parts, sound, settings, ground), sound_(std::move(sound)) {
        Take(settings);
    }

private:
    Views MakeView() override {
        auto view = std::make_unique<ScopeView>(sound_);
        view_ = view.get();
        return {std::move(view), view_};
    }
    bool Take(const json::Value& settings) override {
        const ScopeSettings before = std::exchange(settings_, LoadScope(settings));
        sound_->scope.SetLength(settings_.duration);
        if (settings_.duration == before.duration) return false;
        sound_->TakeAgain();
        return true;
    }
    void ShowLook(const Inks& inks, Ground ground) override {
        view_->SetLook({.lineWidth = settings_.lineWidth, .seam = NeedsEdge(ground) ? ScopeLook{}.seam : 0.0f});
        view_->SetInks(inks, ground);
    }

    const std::shared_ptr<ScopeSound> sound_;
    ScopeSettings settings_;
    ScopeView* view_ = nullptr;
};

class ScopeMiniature : public PixelMiniature {
public:
    void Show(const json::Value& settings, Backing backing) override {
        settings_ = LoadScope(settings);
        ShowOn(GroundOf(backing));
    }

private:
    Inks InksNow() const override { return settings_.sound.inks; }
    // A tone with a few overtones, of which there is more the longer the duration.
    void Render(float scale, const Shade& shade, ui::Pixels& out) const override {
        Scope scope;
        scope.Hold([periods = 1 + settings_.duration / 20.0](double place) {
            const double turn = 2 * std::numbers::pi * periods * (place - 0.5);
            return static_cast<float>(0.62 * std::sin(turn) + 0.3 * std::sin(2 * turn) + 0.16 * std::sin(5 * turn));
        });
        ScopePicture().Paint(scope, {.lineWidth = settings_.lineWidth, .ink = shade, .seam = NeedsEdge(On()) ? ScopeLook{}.seam : 0}, scale, out);
    }

    ScopeSettings settings_;
};

class ScopeType : public SoundType {
public:
    explicit ScopeType(SoundParts parts)
        : SoundType({.id = L"scope", .name = Str::Oscilloscope, .glyph = kGlyph, .size = {320, 120}, .least = {64, 32}}, std::move(parts)) {}

    json::Value Complete(const json::Value& settings) const override {
        return SaveScope(LoadScope(settings), settings.IsObject() ? settings : json::Value::Object());
    }
    std::vector<ReadyMade> ReadyMades() const override {
        return {{},
                {R"({ "colour": "green", "lineWidth": 2 })", {.background = Backing::Tint, .corners = 14}},
                {R"({ "colour": "blue", "gradient": "violet", "direction": "horizontal", "lineWidth": 3.5 })", {.background = Backing::Gradient, .corners = 24}},
                {R"({ "colour": "white", "lineWidth": 1.5, "duration": 50 })", {.background = Backing::Light, .corners = 48}}};
    }
    std::unique_ptr<Miniature> CreateMiniature() const override { return std::make_unique<ScopeMiniature>(); }
    std::unique_ptr<Widget> Start(const json::Value& settings, Ground ground) override {
        return std::make_unique<ScopeWidget>(Parts(), std::make_shared<ScopeSound>(Parts().hearing.now), settings, ground);
    }

protected:
    void AddLines(const CardParts& to, const std::shared_ptr<CardSettings>& now) const override {
        const ScopeSettings scope = LoadScope(now->All());
        AddThickness(to.style, scope.lineWidth, {ScopeSettings::kLeastLine, ScopeSettings::kMostLine, 0.5f}, [now](float v, bool done) { now->Set(L"lineWidth", Rounded(v), done); });
        AddSlider(to.style, Tr(Str::Duration),
                  {Scope::kLeastLength, Scope::kMostLength, 1, [](float v) { return Tr(Str::Milliseconds, Fmt(L"%d", static_cast<int>(std::lround(v)))); }},
                  scope.duration, [now](float v, bool done) { now->Set(L"duration", Rounded(v), done); });
    }
};

}  // namespace

std::unique_ptr<WidgetType> MakeScope(std::shared_ptr<audio::Sessions> sessions, Hearing hearing) {
    return std::make_unique<ScopeType>(SoundParts{std::move(sessions), std::move(hearing)});
}

}  // namespace soundhud::widgets
