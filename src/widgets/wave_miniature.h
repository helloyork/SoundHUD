// How a waveform looks, small and still: in its style, colour and thickness, drawn from a wave that is always the same.
#pragma once

#include <memory>

#include "ui/pixels.h"
#include "widgets/wave_settings.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

class WaveMiniature : public Miniature {
public:
    void Show(const json::Value& settings, Backing backing) override { SetWave(LoadWave(settings), GroundOf(backing)); }
    void SetWave(const WaveSettings& wave, Ground ground);
    const WaveSettings& Shown() const { return wave_; }

protected:
    void Paint(ui::Canvas& canvas) override;

private:
    WaveSettings wave_;
    std::shared_ptr<const ui::Pixels> pixels_;  // null when they have to be made again
    Shade shade_;                               // that they were made with
    Ground ground_ = Ground::Dark;
};

}  // namespace soundhud::widgets
