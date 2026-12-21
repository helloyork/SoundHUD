// Spectrum: how much there is of each frequency in a sound, drawn in one of several styles.
#pragma once

#include <memory>

#include "widgets/sound_widget.h"
#include "widgets/spectrum_picture.h"

namespace soundhud::widgets {

// As it stands in state.json, with what is in sound_settings.h:
//
//   { "style": "bars", "bars": 48, "axis": "logarithmic", "lineWidth": 2.5, "smoothing": 0.4, "mirrored": false }
//
// "style" is "bars", "peaks", "segments", "dots", "reflection", "line", "ring" or "halo". What a style has no use for
// (HasBars and the others in spectrum_picture.h) is kept for the others.
struct SpectrumSettings {
    static constexpr int kLeastBars = 8, kMostBars = 96;
    static constexpr float kLeastLine = 1, kMostLine = 8;  // DIPs

    SoundSettings sound;
    SpectrumStyle style = SpectrumStyle::Bars;
    int bars = 48;
    FrequencyAxis axis = FrequencyAxis::Logarithmic;
    float lineWidth = 2.5f;
    float smoothing = 0.4f;  // Spectrum::SetSmoothing
    bool mirrored = false;

    bool operator==(const SpectrumSettings&) const = default;
};
// The default for what is missing or makes no sense.
SpectrumSettings LoadSpectrum(const json::Value& settings);
// Writes them into `settings`. What else is in there stays.
json::Value SaveSpectrum(const SpectrumSettings& spectrum, json::Value settings = json::Value::Object());

class SpectrumSound : public MomentFollower {
public:
    using MomentFollower::MomentFollower;
    Spectrum spectrum;
    SpectrumMarks marks;

    // Of how many bands it is made from now on, and how they are spread.
    void SetBands(int count, FrequencyAxis axis) {
        if (!spectrum.SetBands(count, axis)) return;
        marks.Restart();
        TakeAgain();
    }

protected:
    void Forget() override {
        spectrum.Restart();
        marks.Restart();
    }
    void Take(int64_t end, double passed, double quiet) override {
        spectrum.Follow(*ring, end, passed, quiet * audio::kRate < Spectrum::kLook);
        marks.Follow(spectrum.Heights(), passed);
    }
};

class SpectrumView : public PixelView {
public:
    explicit SpectrumView(std::shared_ptr<SpectrumSound> sound) : PixelView(sound), sound_(std::move(sound)) {}
    // In look.ink, unless there are inks to follow (SetInks).
    void SetLook(const SpectrumLook& look, FrequencyAxis axis);

protected:
    bool Rests() const override { return sound_->spectrum.Flat() && (look_.style != SpectrumStyle::Peaks || sound_->marks.Landed()); }
    void Render(float scale, const Shade& shade, ui::Pixels& out) override;

private:
    const std::shared_ptr<SpectrumSound> sound_;
    SpectrumLook look_;
    FrequencyAxis axis_ = FrequencyAxis::Logarithmic;
    SpectrumPicture picture_;
};

std::unique_ptr<WidgetType> MakeSpectrum(std::shared_ptr<audio::Sessions> sessions, Hearing hearing = Hearing::Real(2));

}  // namespace soundhud::widgets
