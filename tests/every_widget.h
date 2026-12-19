// One of every type of widget that SoundHUD has, for what has to hold for all of them. None of them hears or finds anything.
#pragma once

#include <functional>
#include <memory>

#include "audio/recorders.h"
#include "fake_players.h"
#include "fake_sessions.h"
#include "features/media.h"
#include "microphone_at.h"
#include "timers_at.h"
#include "widgets/countdown.h"
#include "widgets/media_widget.h"
#include "widgets/meter_widget.h"
#include "widgets/microphone.h"
#include "widgets/output_widget.h"
#include "widgets/scope_widget.h"
#include "widgets/spectrum_widget.h"
#include "widgets/waveform.h"
#include "widgets/widget.h"

// `services` and its stores outlive it.
struct EveryWidget {
    explicit EveryWidget(soundhud::Services& services) : timers(services, services.state) {
        using namespace soundhud;
        using namespace soundhud::widgets;
        const auto sessions = std::make_shared<FakeSessions>();
        types.Add(MakeWaveform(sessions, {}));
        types.Add(MakeSpectrum(sessions, {}));
        types.Add(MakeScope(sessions, {}));
        types.Add(MakeMeter(sessions, {}));
        types.Add(MakeCountdown(timers.timers));
        types.Add(MakeMicrophone(IdleMicrophone(services), std::make_shared<audio::Recorders>(sessions)));
        types.Add(MakeMedia(std::make_shared<PlayerControl>(services, std::make_shared<FakePlayers>())));
        types.Add(MakeOutput([](const std::function<void(const OutputNow&)>&) { return std::shared_ptr<void>(); }));
    }
    TimersAt timers;
    soundhud::widgets::WidgetTypes types;
};
