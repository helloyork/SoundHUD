// The Rules panel: what its lines show and what its switches and sliders do to the rules.
#include <windows.h>

#include <string>
#include <vector>

#include "check.h"
#include "core/tr.h"
#include "features/panels/rules_panel.h"
#include "panel_stage.h"
#include "posted.h"
#include "rules_at.h"

using namespace soundhud;
using rules::AppVolumes;
using rules::VolumeLimit;

namespace {

struct Bench {
    UiThread thread;
    Surroundings around;
    RulesAt at{around.services};
    std::unique_ptr<Panel> panel;
    std::unique_ptr<PanelStage> stage;

    explicit Bench(bool device = true) {
        at.system->Plug(L"speakers", 0.5f, true);
        if (!device) at.endpoint = {};
        at.Start();
        panel = MakeRulesPanel(around.services, at.rules, [endpoint = at.endpoint] { return endpoint; });
        Show();
    }
    void Show() {
        stage = std::make_unique<PanelStage>(*panel, ui::Size{420, 420}, 1.0f);
        // The device is found on another thread.
        if (at.endpoint.volume) CHECK(HandleUntil([&] { return Limit().Enabled(); }));
        Run();
    }
    void Run() {
        for (int i = 0; i < 12; ++i) {
            stage->Step();
            at.system->Pass(0.03);
            at.sessions->Pump();
        }
    }
    std::vector<ui::Toggle*> Switches() { return FindViews<ui::Toggle>(*stage->content); }
    // In the order of the lines.
    ui::Toggle& Limit() { return *Switches()[0]; }
    ui::Toggle& Keys() { return *Switches()[1]; }
    ui::Toggle& Keep() { return *Switches()[2]; }
    ui::Toggle& Fresh() { return *Switches()[3]; }
    ui::Toggle& Unplug() { return *Switches()[4]; }
    std::vector<ui::Slider*> Sliders() { return FindViews<ui::Slider>(*stage->content); }
    void Flip(ui::Toggle& toggle) {
        stage->Click(toggle);
        Run();
    }
    ui::Label* Text(const std::wstring& text) {
        for (ui::Label* l : FindViews<ui::Label>(*stage->content))
            if (l->Text() == text) return l;
        return nullptr;
    }
    // Takes the cap of a slider to this value and holds it there.
    void Drag(ui::Slider& slider, float to) {
        const ui::Rect at_ = slider.WindowBounds();
        const ui::Point from = slider.CapAt(slider.Value()), end = slider.CapAt(to);
        stage->scene.PointerMove({at_.x + from.x, at_.y + from.y});
        stage->scene.PointerDown({at_.x + from.x, at_.y + from.y});
        stage->scene.PointerMove({at_.x + end.x, at_.y + end.y});
        Run();
        held_ = {at_.x + end.x, at_.y + end.y};
    }
    void LetGo() {
        stage->scene.PointerUp(held_);
        Run();
    }

private:
    ui::Point held_;
};

}  // namespace

TEST(RulesPanelShowsOneLineForEachRuleAndNoValueForOneThatIsOff) {
    Bench b;
    CHECK(Texts(*b.stage->content) == (std::vector<std::wstring>{Tr(Str::VolumeLimit), Tr(Str::VolumeKeyNotice), Tr(Str::KeepAppVolumes), Tr(Str::NewAppVolume),
                                                                 Tr(Str::PauseWhenUnplugged), Tr(Str::AppNotificationSounds)}));
    CHECK(b.Switches().size() == 5 && b.Sliders().empty());
    for (const ui::Toggle* t : b.Switches()) CHECK(!t->On() && t->Enabled());
}

TEST(RulesPanelHasRoomForItsLines) {
    Bench b;
    for (const ui::Size size : {b.panel->Info().size, b.panel->Info().least}) {
        PanelStage stage(*b.panel, size, 1.0f);
        b.at.rules->SetLimit(L"speakers", 70);
        b.at.rules->SetNewAppVolume(40);
        stage.Step();
        b.panel->Refresh();
        stage.Step();
        ui::ScrollView& lines = *FindView<ui::ScrollView>(*stage.content);
        CHECK((lines.MaxOffset() == 0) == (size.h == b.panel->Info().size.h));
        // Each switch is as wide as ever, and none is cut by the lower edge.
        const float end = lines.WindowBounds().Bottom();
        for (ui::Toggle* t : FindViews<ui::Toggle>(*stage.content)) {
            CHECK(t->Bounds().w == ui::Toggle().Measure({200, 200}).w);
            CHECK(t->WindowBounds().Bottom() <= end || t->WindowBounds().y >= end);
        }
    }
}

TEST(RulesPanelSwitchesEachRule) {
    Bench b;
    const rules::Rules& r = *b.at.rules;
    b.Flip(b.Keys());
    b.Flip(b.Keep());
    b.Flip(b.Unplug());
    CHECK(r.TakesVolumeKeys() && r.KeepsAppVolumes() && r.PausesWhenUnplugged());
    b.Flip(b.Fresh());
    CHECK(r.NewAppVolume() == 50 && Says(*b.stage->content, L"50%") && b.Sliders().size() == 1);
    b.Flip(b.Keys());
    b.Flip(b.Keep());
    b.Flip(b.Unplug());
    b.Flip(b.Fresh());
    CHECK(!r.TakesVolumeKeys() && !r.KeepsAppVolumes() && !r.PausesWhenUnplugged() && r.NewAppVolume() == AppVolumes::kAsIs);
    CHECK(b.Sliders().empty());
}

TEST(RulesPanelStartsTheLimitAtWhatTheDeviceIsSetToAndGivesBackWhatItTook) {
    Bench b;
    b.at.volume->level = 0.93f;
    b.at.system->SetVolume(L"speakers", 0.93f);
    b.Run();
    b.Flip(b.Limit());
    CHECK(b.at.rules->Limit(L"speakers") == 80 && Says(*b.stage->content, L"80%"));
    CHECK((*b.at.system)[L"speakers"].volume == 0.8f);
    ui::Slider& slider = *b.Sliders()[0];
    b.Drag(slider, 0.4f);
    CHECK(b.at.rules->Limit(L"speakers") == 40 && Says(*b.stage->content, L"40%") && (*b.at.system)[L"speakers"].volume == 0.4f);
    // As far as it goes it is no limit, but the slider stays in the hand.
    b.Drag(slider, 1.0f);
    CHECK(b.at.rules->Limit(L"speakers") == VolumeLimit::kNone && b.Sliders().size() == 1 && b.Limit().On());
    CHECK((*b.at.system)[L"speakers"].volume == 0.93f);
    b.Drag(slider, 0.02f);
    CHECK(b.at.rules->Limit(L"speakers") == VolumeLimit::kLeast && Says(*b.stage->content, L"5%"));
    b.Drag(slider, 0.6f);
    b.LetGo();
    CHECK(b.at.rules->Limit(L"speakers") == 60 && b.Limit().On());
    b.Flip(b.Limit());
    CHECK(b.at.rules->Limit(L"speakers") == VolumeLimit::kNone && b.Sliders().empty() && (*b.at.system)[L"speakers"].volume == 0.93f);
    // On again it is where it was.
    b.Flip(b.Limit());
    CHECK(b.at.rules->Limit(L"speakers") == 60);
    // When the panel goes, what was taken stays taken.
    b.stage.reset();
    b.at.rules->SetLimit(L"speakers", VolumeLimit::kNone);
    b.at.system->Pass(1);
    CHECK((*b.at.system)[L"speakers"].volume == 0.6f);
}

TEST(RulesPanelSwitchesOffWhatIsDraggedToTheEnd) {
    Bench b;
    b.Flip(b.Fresh());
    ui::Slider& slider = *b.Sliders()[0];
    b.Drag(slider, 0.35f);
    CHECK(b.at.rules->NewAppVolume() == 35);
    b.Drag(slider, 1.0f);
    CHECK(b.at.rules->NewAppVolume() == AppVolumes::kAsIs && b.Fresh().On());
    b.LetGo();
    CHECK(!b.Fresh().On() && b.Sliders().empty());
}

TEST(RulesPanelHasNoLimitWithoutADevice) {
    Bench b(false);
    CHECK(!b.Limit().Enabled() && b.Keep().Enabled());
}

TEST(RulesPanelOpensTheListOfAppsUnderItsLine) {
    Bench b;
    b.at.sounds = {{{L"chat", L"chat.tray"}, L"Chat", L"", false}, {{L"mail"}, L"Mail", L"", true}};
    CHECK(b.Switches().size() == 5);
    b.stage->Click(*b.Text(Tr(Str::AppNotificationSounds)));
    b.Run();
    CHECK(b.Switches().size() == 7 && !b.Switches()[5]->On() && b.Switches()[6]->On());
    CHECK(b.Text(L"Chat") && b.Text(L"Mail"));
    b.Flip(*b.Switches()[5]);
    CHECK(b.at.switched == (std::vector<std::pair<std::wstring, bool>>{{L"chat", true}}) && b.Switches()[5]->On());
    // Windows does not take it.
    b.at.refusesSounds = true;
    b.Flip(*b.Switches()[6]);
    CHECK(b.around.notices.shown.size() == 1 && b.around.notices.shown[0].title == L"Mail" && b.around.notices.shown[0].text == Tr(Str::CouldNotChange));
    CHECK(b.Switches()[6]->On());
    b.stage->Click(*b.Text(Tr(Str::AppNotificationSounds)));
    b.Run();
    CHECK(b.Switches().size() == 5);
}

TEST(RulesPanelSaysWhenNoAppSendsNotifications) {
    Bench b;
    b.stage->Click(*b.Text(Tr(Str::AppNotificationSounds)));
    b.Run();
    CHECK(Says(*b.stage->content, Tr(Str::NoAppsWithNotifications)) && b.Switches().size() == 5);
}

TEST(RulesPanelGoesWhileWindowsIsAsked) {
    Bench b;
    b.at.sounds = {{{L"mail"}, L"Mail", L"", true}};
    b.stage->Click(*b.Text(Tr(Str::AppNotificationSounds)));
    b.stage.reset();
    HandlePosted();
    b.Show();
    CHECK(b.Switches().size() == 5);  // folded again
}
