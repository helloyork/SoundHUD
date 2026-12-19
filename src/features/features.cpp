#include "features/features.h"

#include "audio/app_routes.h"
#include "audio/bluetooth.h"
#include "audio/device_format.h"
#include "audio/recorders.h"
#include "audio/sessions.h"
#include "audio/streams.h"
#include "core/tr.h"
#include "features/ab.h"
#include "features/app_recording.h"
#include "features/media.h"
#include "features/memo.h"
#include "features/mic_test.h"
#include "features/microphone.h"
#include "features/mute.h"
#include "features/output.h"
#include "features/panels/media_panel.h"
#include "features/panels/mic_panel.h"
#include "features/panels/noise_panel.h"
#include "features/panels/output_panel.h"
#include "features/panels/paths_panel.h"
#include "features/panels/record_panel.h"
#include "features/panels/replay_panel.h"
#include "features/panels/rules_panel.h"
#include "features/panels/scenes_panel.h"
#include "features/panels/settings_panel.h"
#include "features/panels/timers_panel.h"
#include "features/panels/volume_panel.h"
#include "features/panels/wheel_panel.h"
#include "features/panels/who_panel.h"
#include "features/replay.h"
#include "features/scenes.h"
#include "features/sectors.h"
#include "features/silencer.h"
#include "features/solo.h"
#include "features/timers.h"
#include "features/timers_system.h"
#include "rules/rules.h"

namespace soundhud {

namespace {

class OpenOverlay : public SectorAction {
public:
    explicit OpenOverlay(Shell& shell) : shell_(shell) {}
    wheel::Item Describe(HWND) override { return {Tr(Str::Overlay), 0xE8A9}; }  // ViewAll
    void Run(HWND) override { shell_.ToggleOverlay(); }

private:
    Shell& shell_;
};

class ToggleWidgets : public SectorAction {
public:
    explicit ToggleWidgets(Shell& shell) : shell_(shell) {}
    wheel::Item Describe(HWND) override {
        if (!shell_.HasWidgets()) return {Tr(Str::AddWidget), 0xE710};  // Add
        return shell_.WidgetsShown() ? wheel::Item{Tr(Str::HideWidgets), 0xE77A} : wheel::Item{Tr(Str::ShowWidgets), 0xE718, true};  // Unpin, Pin
    }
    void Run(HWND) override { shell_.ToggleWidgets(); }

private:
    Shell& shell_;
};

std::shared_ptr<rules::Rules> MakeRules(Services& services, const std::shared_ptr<audio::Sessions>& sessions) {
    rules::Rules::Parts parts = rules::Rules::WindowsParts();
    parts.system = WindowsTimersSystem();
    parts.sessions = sessions;
    parts.players = WindowsPlayers();
    parts.outputs = WindowsOutputs();
    return std::make_shared<rules::Rules>(services, std::move(parts));
}

}  // namespace

void RegisterFeatures(Services& services, Actions& actions, Panels& panels, const std::shared_ptr<audio::Sessions>& sessions,
                      const std::shared_ptr<Sectors>& sectors) {
    actions.Add(L"overlay", std::make_unique<OpenOverlay>(services.shell));
    actions.Add(L"widgets", std::make_unique<ToggleWidgets>(services.shell));
    const auto outputs = std::make_shared<Outputs>(services);
    RegisterOutput(services, actions, outputs);
    const auto players = std::make_shared<PlayerControl>(services);
    RegisterMedia(services, actions, players);
    RegisterMute(services, actions, sessions);
    const MicrophoneParts microphone = RegisterMicrophone(services, actions);
    const std::shared_ptr<MicTest> test = RegisterMicTest(services, actions, microphone.microphone);
    RegisterMemo(services, actions, microphone.microphone);
    const auto silencer = std::make_shared<Silencer>(services, sessions);
    const std::shared_ptr<SoloStatus> solo = RegisterSolo(actions, silencer);
    const std::shared_ptr<AbStatus> ab = RegisterAb(services, actions, sessions, silencer);
    const std::shared_ptr<rules::Rules> rules = MakeRules(services, sessions);
    panels.Add(MakeVolumePanel(services, rules->ByHand(), solo, ab, outputs, audio::WindowsRoutes()));
    panels.Add(MakeOutputPanel(services, outputs, audio::WindowsFormats()));
    panels.Add(MakeMediaPanel(services, players));
    panels.Add(MakeMicPanel(services, microphone, test));
    const std::shared_ptr<Timers> timers = RegisterTimers(services, actions, sessions);
    panels.Add(MakeTimersPanel(services, timers));
    const std::shared_ptr<Scenes> scenes = RegisterScenes(services, actions,
                                                          {.sessions = Underneath(silencer, rules->ForNow()),
                                                           .forGood = Underneath(silencer, rules->ByHand()),
                                                           .system = WindowsTimersSystem(),
                                                           .outputs = outputs,
                                                           .microphone = microphone,
                                                           .solo = solo,
                                                           .timers = timers,
                                                           .limit = [rules](const std::wstring& device) { return rules->Limit(device) / 100.0f; },
                                                           .startsAt = [rules](const audio::Session& s) { return rules->AtStart(s); },
                                                           .exists = {},
                                                           .carries = audio::WindowsBuild() >= 22000});
    panels.Add(MakeScenesPanel(services, scenes));
    const auto replay = std::make_shared<Replay>(services.settings);
    RegisterReplay(services, actions, replay);
    const auto listening = std::make_shared<Listening>(sessions);
    RegisterWho(services, actions, panels, listening);
    RegisterNoise(services, panels, listening);
    panels.Add(MakePathsPanel(services, {.sessions = sessions,
                                         .recorders = std::make_shared<audio::Recorders>(),
                                         .outputs = outputs,
                                         .inputs = microphone.inputs,
                                         .routes = audio::WindowsRoutes(),
                                         .headsets = audio::WindowsHeadsets()}));
    RegisterReplayPanel(services, panels, replay, sessions);
    panels.Add(MakeRecordPanel(services, RegisterAppRecording(services, actions, sessions), sessions));
    panels.Add(MakeRulesPanel(services, rules));
    panels.Add(MakeWheelPanel(services, sectors, scenes));
    panels.Add(MakeSettingsPanel(services, panels.ChosenBackground(), replay, microphone.microphone));
}

}  // namespace soundhud
