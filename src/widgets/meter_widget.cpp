#include "widgets/meter_widget.h"

#include <utility>

#include "ui/canvas.h"

namespace soundhud::widgets {

namespace {

constexpr wchar_t kGlyph = 0xEC4A;  // SpeedHigh: the dial of an instrument

class MeterWidget : public SoundWidget {
public:
    MeterWidget(const SoundParts& parts, std::shared_ptr<MeterSound> sound, const json::Value& settings, Ground ground)
        : SoundWidget(parts, sound, settings, ground), sound_(std::move(sound)) {}

private:
    Views MakeView() override {
        auto view = std::make_unique<MeterView>(sound_);
        view_ = view.get();
        return {std::move(view), &view_->Sound()};
    }
    bool Take(const json::Value&) override { return false; }
    void ShowLook(const Inks& inks, Ground ground) override { view_->SetLook(inks, ground); }

    const std::shared_ptr<MeterSound> sound_;
    MeterView* view_ = nullptr;
};

class MeterMiniature : public Miniature {
public:
    void Show(const json::Value& settings, Backing backing) override {
        inks_ = LoadSound(settings).inks;
        ground_ = GroundOf(backing);
        Invalidate();
    }

protected:
    void Paint(ui::Canvas& canvas) override {
        Meter meter;
        meter.Hold(-16, -23, -7, -13);
        PaintMeter(canvas, meter, PlanOf(GetSize()), {.ink = inks_.Now(ground_), .ground = ground_});
    }

private:
    Inks inks_;
    Ground ground_ = Ground::Dark;
};

class MeterType : public SoundType {
public:
    explicit MeterType(SoundParts parts)
        : SoundType({.id = L"meter", .name = Str::LevelMeter, .glyph = kGlyph, .size = {320, 56}, .least = {20, 20}}, std::move(parts)) {}

    json::Value Complete(const json::Value& settings) const override {
        json::Value all = settings.IsObject() ? settings : json::Value::Object();
        SaveSound(LoadSound(settings), &all);
        return all;
    }
    std::vector<ReadyMade> ReadyMades() const override {
        return {{},
                {R"({ "colour": "green", "gradient": "amber" })", {.background = Backing::Dark, .corners = 14}},
                {R"({ "colour": "violet", "gradient": "amber" })", {.background = Backing::Gradient, .corners = 24}},
                {R"({ "colour": "white" })", {.background = Backing::Light, .corners = 24}}};
    }
    std::unique_ptr<Miniature> CreateMiniature() const override { return std::make_unique<MeterMiniature>(); }
    std::unique_ptr<Widget> Start(const json::Value& settings, Ground ground) override {
        return std::make_unique<MeterWidget>(Parts(), std::make_shared<MeterSound>(Parts().hearing.now), settings, ground);
    }
};

}  // namespace

std::unique_ptr<WidgetType> MakeMeter(std::shared_ptr<audio::Sessions> sessions, Hearing hearing) {
    return std::make_unique<MeterType>(SoundParts{std::move(sessions), std::move(hearing)});
}

}  // namespace soundhud::widgets
