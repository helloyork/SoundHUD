#include "widgets/spectrum_widget.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "core/log.h"
#include "widgets/pixel_miniature.h"
#include "widgets/setting_lines.h"

namespace soundhud::widgets {

namespace {

constexpr wchar_t kGlyph = 0xE908;  // a row of bars

constexpr std::pair<SpectrumStyle, const wchar_t*> kStyles[] = {
    {SpectrumStyle::Bars, L"bars"},             {SpectrumStyle::Peaks, L"peaks"}, {SpectrumStyle::Segments, L"segments"}, {SpectrumStyle::Dots, L"dots"},
    {SpectrumStyle::Reflection, L"reflection"}, {SpectrumStyle::Line, L"line"},   {SpectrumStyle::Ring, L"ring"},         {SpectrumStyle::Halo, L"halo"}};

SpectrumLook LookOf(const SpectrumSettings& s, Ground ground) {
    return {.style = s.style, .bars = s.bars, .lineWidth = s.lineWidth, .mirrored = s.mirrored,
            .seam = NeedsEdge(ground) ? SpectrumLook{}.seam : 0, .onLight = ground == Ground::Light};
}

}  // namespace

SpectrumSettings LoadSpectrum(const json::Value& settings) {
    SpectrumSettings s;
    s.sound = LoadSound(settings);
    const std::wstring style = settings[L"style"].AsString();
    for (const auto& [value, name] : kStyles)
        if (style == name) s.style = value;
    s.bars = static_cast<int>(Between(settings[L"bars"], static_cast<float>(s.bars), SpectrumSettings::kLeastBars, SpectrumSettings::kMostBars));
    if (settings[L"axis"].AsString() == L"linear") s.axis = FrequencyAxis::Linear;
    s.lineWidth = Between(settings[L"lineWidth"], s.lineWidth, SpectrumSettings::kLeastLine, SpectrumSettings::kMostLine);
    s.smoothing = Between(settings[L"smoothing"], s.smoothing, 0, 1);
    s.mirrored = settings[L"mirrored"].AsBool(s.mirrored);
    return s;
}

json::Value SaveSpectrum(const SpectrumSettings& spectrum, json::Value settings) {
    SaveSound(spectrum.sound, &settings);
    SaveDirection(spectrum.sound.inks, &settings);
    for (const auto& [value, name] : kStyles)
        if (spectrum.style == value) settings.Set(L"style", name);
    settings.Set(L"bars", spectrum.bars);
    settings.Set(L"axis", spectrum.axis == FrequencyAxis::Linear ? L"linear" : L"logarithmic");
    settings.Set(L"lineWidth", Rounded(spectrum.lineWidth));
    settings.Set(L"smoothing", Rounded(spectrum.smoothing));
    settings.Set(L"mirrored", spectrum.mirrored);
    return settings;
}

void SpectrumView::SetLook(const SpectrumLook& look, FrequencyAxis axis) {
    look_ = look;
    axis_ = axis;
    SetShade(look.ink);
    Again();
}

// How many bands there are depends on how large the picture is, which is known here.
void SpectrumView::Render(float scale, const Shade& shade, ui::Pixels& out) {
    look_.ink = shade;
    sound_->SetBands(SpectrumPicture::BandsIn(look_, scale, out.width, out.height), axis_);
    picture_.Paint(sound_->spectrum.Heights(), sound_->marks.Places(), look_, scale, out);
}

namespace {

class SpectrumWidget : public SoundWidget {
public:
    SpectrumWidget(const SoundParts& parts, std::shared_ptr<SpectrumSound> sound, const json::Value& settings, Ground ground)
        : SoundWidget(parts, sound, settings, ground), sound_(std::move(sound)) {
        Take(settings);
    }

private:
    Views MakeView() override {
        auto view = std::make_unique<SpectrumView>(sound_);
        view_ = view.get();
        return {std::move(view), view_};
    }
    bool Take(const json::Value& settings) override {
        settings_ = LoadSpectrum(settings);
        sound_->spectrum.SetSmoothing(settings_.smoothing);
        return false;  // the view takes the rest, and what is different about it shows by itself
    }
    void ShowLook(const Inks& inks, Ground ground) override {
        view_->SetLook(LookOf(settings_, ground), settings_.axis);
        view_->SetInks(inks, ground);
    }

    const std::shared_ptr<SpectrumSound> sound_;
    SpectrumSettings settings_;
    SpectrumView* view_ = nullptr;
};

class SpectrumMiniature : public PixelMiniature {
public:
    void Show(const json::Value& settings, Backing backing) override {
        settings_ = LoadSpectrum(settings);
        ShowOn(GroundOf(backing));
    }

private:
    Inks InksNow() const override { return settings_.sound.inks; }
    void Render(float scale, const Shade& shade, ui::Pixels& out) const override {
        SpectrumLook look = LookOf(settings_, On());
        look.ink = shade;
        std::vector<float> heights(static_cast<size_t>(SpectrumPicture::BandsIn(look, scale, out.width, out.height))), marks(heights.size());
        // Like music: a lot of bass, less and less towards the top, and a few tones that stand out.
        for (size_t i = 0; i < heights.size(); ++i) {
            const float at = (i + 0.5f) / heights.size(), turns = 2 * std::numbers::pi_v<float> * at;
            heights[i] = std::clamp((0.86f - 0.55f * at) * (0.74f + 0.3f * std::sin(2.6f * turns + 0.4f) * std::cos(4.3f * turns)), 0.05f, 1.0f);
            // Of so few heights as a small halo has, that would be a plain ring. This has three waves.
            if (look.style == SpectrumStyle::Halo) heights[i] = (1 - 0.2f * at) * (0.6f + 0.12f * std::cos(1.5f * turns));
            // On the bars that rise, and above those that fall.
            marks[i] = std::min(1.0f, heights[i] + 0.04f + 0.13f * std::fabs(std::sin(1.7f * static_cast<float>(i) + 0.6f)));
        }
        SpectrumPicture().Paint(heights, marks, look, scale, out);
    }

    SpectrumSettings settings_;
};

class SpectrumType : public SoundType {
public:
    explicit SpectrumType(SoundParts parts)
        : SoundType({.id = L"spectrum", .name = Str::Spectrum, .glyph = kGlyph, .size = {320, 120}, .least = {48, 32}}, std::move(parts)) {}

    json::Value Complete(const json::Value& settings) const override {
        return SaveSpectrum(LoadSpectrum(settings), settings.IsObject() ? settings : json::Value::Object());
    }
    std::vector<ReadyMade> ReadyMades() const override {
        return {{},
                {R"({ "style": "segments", "bars": 32, "colour": "green", "gradient": "amber" })", {.background = Backing::Tint, .corners = 12}},
                {R"({ "style": "line", "colour": "accent", "gradient": "violet", "direction": "horizontal" })", {.background = Backing::Gradient, .corners = 24}},
                {R"({ "style": "halo", "colour": "amber", "gradient": "violet" })"}};
    }
    std::unique_ptr<Miniature> CreateMiniature() const override { return std::make_unique<SpectrumMiniature>(); }
    std::unique_ptr<Widget> Start(const json::Value& settings, Ground ground) override {
        return std::make_unique<SpectrumWidget>(Parts(), std::make_shared<SpectrumSound>(Parts().hearing.now), settings, ground);
    }

protected:
    std::vector<Style> Styles() const override {
        return {{L"bars", Str::Bars}, {L"peaks", Str::PeaksStyle}, {L"segments", Str::SegmentsStyle}, {L"dots", Str::DotsStyle},
                {L"reflection", Str::ReflectionStyle}, {L"line", Str::Line}, {L"ring", Str::CircleStyle}, {L"halo", Str::HaloStyle}};
    }
    // So few bars that what is special about each style can be seen on a tile.
    void Plain(json::Value* settings) const override {
        const SpectrumStyle style = LoadSpectrum(*settings).style;
        const bool cells = style == SpectrumStyle::Segments || style == SpectrumStyle::Dots;
        settings->Set(L"bars", cells ? 7 : style == SpectrumStyle::Peaks ? 9 : style == SpectrumStyle::Reflection ? 12 : 16);
        settings->Set(L"lineWidth", 2);
    }
    void AddLines(const CardParts& to, const std::shared_ptr<CardSettings>& now) const override {
        const SpectrumSettings spectrum = LoadSpectrum(now->All());
        ui::View* const bars = AddSlider(to.style, Tr(Str::BarCount),
                                         {SpectrumSettings::kLeastBars, SpectrumSettings::kMostBars, 4, [](float v) { return Fmt(L"%d", static_cast<int>(std::lround(v))); }},
                                         static_cast<float>(spectrum.bars),
                                         [now](float v, bool done) { now->Set(L"bars", static_cast<int>(std::lround(v)), done); }).Parent();
        ui::View* const line = AddThickness(to.style, spectrum.lineWidth, {SpectrumSettings::kLeastLine, SpectrumSettings::kMostLine, 0.5f},
                                            [now](float v, bool done) { now->Set(L"lineWidth", Rounded(v), done); }).Parent();
        // One or the other, in the same place, or neither.
        now->Follow([bars, line](const json::Value& all) {
            const SpectrumStyle style = LoadSpectrum(all).style;
            bars->SetVisible(HasBars(style));
            line->SetVisible(HasLine(style));
        });
        AddSmoothing(to.style, spectrum.smoothing, [now](float v, bool done) { now->Set(L"smoothing", Rounded(v), done); });
        auto& axis = AddLine(to.style, Tr(Str::Frequency)).Add<ui::DropDown>(std::vector<ui::Choice>{{Tr(Str::Logarithmic)}, {Tr(Str::Linear)}},
                                                                            spectrum.axis == FrequencyAxis::Linear ? 1 : 0);
        axis.SetGrow(1);
        axis.onSelect = [now, &axis](int i) {
            axis.SetSelected(i);
            now->Set(L"axis", i ? L"linear" : L"logarithmic");
        };
        // Off and grey where it has no meaning, and as it was with the next style that has two ways.
        ui::Toggle& mirror = AddSwitch(to.style, Tr(Str::Mirror), spectrum.mirrored, [now](bool on) { now->Set(L"mirrored", on); });
        now->Follow([&mirror](const json::Value& all) {
            const SpectrumSettings its = LoadSpectrum(all);
            mirror.SetOn(its.mirrored && CanMirror(its.style));
            mirror.SetEnabled(CanMirror(its.style));
        });
    }
};

}  // namespace

std::unique_ptr<WidgetType> MakeSpectrum(std::shared_ptr<audio::Sessions> sessions, Hearing hearing) {
    return std::make_unique<SpectrumType>(SoundParts{std::move(sessions), std::move(hearing)});
}

}  // namespace soundhud::widgets
