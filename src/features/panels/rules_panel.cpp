#include "features/panels/rules_panel.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/log.h"
#include "core/tr.h"
#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/picture.h"
#include "ui/scene.h"
#include "ui/scroll.h"

namespace soundhud {

namespace {

using namespace ui;
using rules::AppSound;
using rules::AppVolumes;
using rules::VolumeLimit;

constexpr wchar_t kRules = 0xE945;                  // LightningBolt
constexpr wchar_t kUnfold = 0xE70D, kFold = 0xE70E;  // ChevronDown, ChevronUp
constexpr int kLeast = VolumeLimit::kLeast, kAll = 100;
constexpr int kFirstNewAppVolume = 50;

// A line: the name on the left, in grey, and the switch on the right.
class Line : public Row {
public:
    explicit Line(Str text) : Row(12.0f) {
        SetHeight(theme::kControlHeight);
        name_ = &Add<Label>(Tr(text));
        name_->SetColor(theme::kTextDim);
        name_->SetTipWhenTrimmed(true);
        room_ = &Add<Spacer>();
        toggle_ = &Add<Toggle>();
    }
    Toggle& Switch() { return *toggle_; }

protected:
    Label* name_;
    Spacer* room_;
    Toggle* toggle_;
};

// One with a percentage as well, which is there while it is on. At 100 % there is nothing left of the rule, so that is off;
// but the slider stays for as long as somebody has it in the hand.
class PercentLine : public Line {
public:
    explicit PercentLine(Str text) : Line(text) {
        value_ = &Add<Row>(theme::kGap);
        value_->SetMargin({0, 0, 4, 0});
        slider_ = &value_->Add<Slider>();
        percent_ = &value_->Add<Label>(L"", TextStyle::Strong);
        percent_->SetTextAlign(TextAlign::Far);
        percent_->SetWidth(std::ceil(TextBlock(L"100%", TextStyle::Strong).Measure(kUnbounded).w));
        MoveChild(Children().size() - 1, Children().size() - 2);  // the switch is the last
        slider_->onChange = [this](float value) {
            held_ = true;
            Say(PercentOf(value));
            Call(onPercent, PercentOf(value));
        };
        slider_->onCommit = [this](float) {
            held_ = false;
            Call(onLetGo);
        };
    }
    std::function<void(int percent)> onPercent;
    std::function<void()> onLetGo;

    void Set(int percent) {
        if (held_) return;
        const bool on = percent < kAll;
        toggle_->SetOn(on);
        value_->SetVisible(on);
        if (!on) return;
        slider_->SetValue(percent / 100.0f);
        Say(percent);
    }
    // What it is about, beside the name.
    void SetSign(wchar_t glyph, const std::wstring& tip) {
        if (!sign_) {
            sign_ = &Add<Sign>();
            MoveChild(Children().size() - 1, 1);
            sign_->SetMargin({-10, 0, 0, 0});  // its glyph is in the middle of more room
        }
        sign_->SetVisible(glyph != 0);
        sign_->Set(glyph);
        sign_->SetTip(tip);
    }

private:
    // A glyph that has a tip.
    class Sign : public View {
    public:
        Sign() {
            icon_ = &Add<Icon>(wchar_t(0), theme::kIcon, theme::kTextFaint);
            SetSize(28, 28);
        }
        void Set(wchar_t glyph) { icon_->SetGlyph(glyph); }

    protected:
        bool TakesPointer() const override { return true; }
        void OnLayout() override { icon_->Arrange({6, 6, 16, 16}); }

    private:
        Icon* icon_;
    };

    static int PercentOf(float value) { return std::clamp(static_cast<int>(std::lround(value * 100)), kLeast, kAll); }
    void Say(int percent) { percent_->SetText(Fmt(L"%d%%", percent)); }

    Row* value_;
    Slider* slider_;
    Label* percent_;
    Sign* sign_ = nullptr;
    bool held_ = false;
};

// One that opens what is below it.
class OpenLine : public Pressable {
public:
    explicit OpenLine(Str text) {
        auto& line = Add<Row>(12.0f);
        line.SetHeight(theme::kControlHeight);
        name_ = &line.Add<Label>(Tr(text));
        name_->SetColor(theme::kTextDim);
        line.Add<Spacer>();
        arrow_ = &line.Add<Icon>(kUnfold, 12.0f, theme::kTextDim);
        arrow_->SetMargin({0, 0, 14, 0});  // under the middle of the switches
        line_ = &line;
    }
    void SetOpen(bool open) { arrow_->SetGlyph(open ? kFold : kUnfold); }

protected:
    Size OnMeasure(Size available) override { return line_->Measure(available); }
    void OnLayout() override { line_->Arrange(LocalBounds()); }
    void OnHoverChanged() override {
        Pressable::OnHoverChanged();
        arrow_->SetColor(Hovered() ? theme::kText : theme::kTextDim);
        name_->SetColor(Hovered() ? theme::kText : theme::kTextDim);
    }

private:
    Row* line_;
    Label* name_;
    Icon* arrow_;
};

class SoundRow : public Row {
public:
    SoundRow() : Row(10.0f) {
        SetHeight(theme::kControlHeight);
        picture_ = &Add<Picture>();
        picture_->SetSize(20, 20);
        name_ = &Add<Label>();
        name_->SetGrow(1);
        name_->SetTipWhenTrimmed(true);
        toggle_ = &Add<Toggle>();
        toggle_->onChange = [this](bool on) { Call(onSwitch, on); };
    }
    std::function<void(bool on)> onSwitch;
    void Bind(const AppSound& app) {
        if (app.picture.empty()) picture_->SetGlyph(0xEA8F);  // Ringer
        else picture_->SetProgram(app.picture);
        name_->SetText(app.name);
        toggle_->SetOn(app.on);
    }

private:
    Picture* picture_;
    Label* name_;
    Toggle* toggle_;
};

class RulesPanel : public Panel {
public:
    RulesPanel(Services& services, std::shared_ptr<rules::Rules> rules, std::function<audio::VolumeEndpoint()> find)
        : Panel(services, {.id = L"rules",
                           .title = Str::Rules,
                           .glyph = kRules,
                           .intent = Intent::Settings,
                           .size = {380, 287},   // the six lines
                           .least = {372, 205}}),  // the line of the limit with its slider, in either language; four lines
          rules_(std::move(rules)),
          device_(std::move(find)) {}

    std::unique_ptr<View> CreateView() override {
        alive_ = std::make_shared<int>(0);
        trying_ = rules_->Trying();
        auto scroll = std::make_unique<ScrollView>();
        scroll_ = scroll.get();
        Column& lines = scroll->Content();
        lines.SetPadding({theme::kPadding, 0, theme::kPadding, theme::kPadding});
        lines.SetGap(theme::kGap);

        limit_ = &lines.Add<PercentLine>(Str::VolumeLimit);
        limit_->Switch().onChange = [this](bool on) { SwitchLimit(on); };
        limit_->onPercent = [this](int percent) { rules_->SetLimit(device_.DeviceId(), percent); };
        limit_->onLetGo = [this] { Refresh(); };

        keys_ = &lines.Add<Line>(Str::VolumeKeyNotice);
        keys_->Switch().onChange = [this](bool on) { rules_->TakeVolumeKeys(on); };

        keep_ = &lines.Add<Line>(Str::KeepAppVolumes);
        keep_->Switch().onChange = [this](bool on) { rules_->KeepAppVolumes(on); };

        fresh_ = &lines.Add<PercentLine>(Str::NewAppVolume);
        fresh_->Switch().onChange = [this](bool on) {
            if (!on) lastNew_ = rules_->NewAppVolume();
            rules_->SetNewAppVolume(on ? lastNew_ : AppVolumes::kAsIs);
            Refresh();
        };
        fresh_->onPercent = [this](int percent) { rules_->SetNewAppVolume(percent); };
        fresh_->onLetGo = [this] { Refresh(); };

        unplug_ = &lines.Add<Line>(Str::PauseWhenUnplugged);
        unplug_->Switch().onChange = [this](bool on) { rules_->PauseWhenUnplugged(on); };

        sounds_ = &lines.Add<OpenLine>(Str::AppNotificationSounds);
        sounds_->onClick = [this] { Open(!open_); };
        list_ = &lines.Add<SoundList>();
        none_ = &lines.Add<Placeholder>(Tr(Str::NoAppsWithNotifications));
        none_->SetHeight(theme::kControlHeight);
        open_ = false;
        read_ = false;

        device_.Watch([this] { Refresh(); });
        limits_ = rules_->WatchLimits([this] { Refresh(); });
        return scroll;
    }

    void DestroyView() override {
        device_.Release();
        limits_.reset();
        trying_.reset();
        alive_.reset();
        scroll_ = nullptr;
        limit_ = fresh_ = nullptr;
        keys_ = keep_ = unplug_ = nullptr;
        sounds_ = nullptr;
        list_ = nullptr;
        none_ = nullptr;
    }

    void Refresh() override {
        if (!scroll_) return;
        const bool device = device_.Known() && device_.Ok();
        limit_->Set(device ? rules_->Limit(device_.DeviceId()) : kAll);
        limit_->SetEnabled(device);
        limit_->SetSign(device ? audio::Glyph(device_.Form()) : 0, device ? device_.DeviceName() : L"");
        keys_->Switch().SetOn(rules_->TakesVolumeKeys());
        keep_->Switch().SetOn(rules_->KeepsAppVolumes());
        fresh_->Set(rules_->NewAppVolume());
        unplug_->Switch().SetOn(rules_->PausesWhenUnplugged());
        sounds_->SetOpen(open_);
        list_->SetVisible(open_ && !apps_.empty());
        none_->SetVisible(open_ && read_ && apps_.empty());
        if (!open_) return;
        list_->Sync<SoundRow>(apps_, [](const AppSound& a) { return a.ids.front(); },
                              [this](SoundRow& row, const AppSound& a) {
                                  row.Bind(a);
                                  row.onSwitch = [this, id = a.ids.front()](bool on) { SwitchSound(id, on); };
                              });
    }

private:
    class SoundList : public Column, public Keyed {
    public:
        SoundList() : Keyed(static_cast<View&>(*this)) {}
    };

    void SwitchLimit(bool on) {
        const std::wstring& id = device_.DeviceId();
        if (on) {
            const auto last = lastLimit_.find(id);
            rules_->SetLimit(id, last != lastLimit_.end() ? last->second : rules::FirstLimit(device_.Percent()));
        } else {
            lastLimit_[id] = rules_->Limit(id);
            rules_->SetLimit(id, VolumeLimit::kNone);
        }
        Refresh();
    }

    void Open(bool open) {
        open_ = open;
        Refresh();
        if (open) ReadSounds();
    }

    void ReadSounds() {
        rules_->ReadSounds([this, alive = std::weak_ptr<int>(alive_)](std::vector<AppSound> apps) {
            if (alive.expired()) return;
            const bool first = !std::exchange(read_, true);
            apps_ = std::move(apps);
            Refresh();
            // The list opens below the lower edge; what was asked for is to be seen.
            if (!first || !open_) return;
            if (Scene* scene = scroll_->GetScene()) scene->Layout();
            scroll_->ScrollTo(sounds_->Bounds().y, true);
        });
    }

    // There at once; what Windows has afterwards is read again if it did not take it.
    void SwitchSound(const std::wstring& id, bool on) {
        const auto app = std::ranges::find_if(apps_, [&](const AppSound& a) { return a.ids.front() == id; });
        if (app == apps_.end()) return;
        app->on = on;
        rules_->SwitchSound(*app, on, [this, name = app->name, picture = app->picture, alive = std::weak_ptr<int>(alive_)](bool worked) {
            if (worked) return;
            services_.notices.Show({name, Tr(Str::CouldNotChange), picture, 0xEA8F, Notice::Tone::Quiet, services_.shell.Foreground()});
            if (!alive.expired()) ReadSounds();
        });
    }

    const std::shared_ptr<rules::Rules> rules_;
    audio::MasterVolume device_;  // the current one
    std::map<std::wstring, int> lastLimit_;  // what each device had when its limit was switched off
    int lastNew_ = kFirstNewAppVolume;
    std::vector<AppSound> apps_;

    // Only with a view.
    std::shared_ptr<int> alive_;
    std::shared_ptr<void> trying_, limits_;
    ScrollView* scroll_ = nullptr;
    PercentLine *limit_ = nullptr, *fresh_ = nullptr;
    Line *keys_ = nullptr, *keep_ = nullptr, *unplug_ = nullptr;
    OpenLine* sounds_ = nullptr;
    SoundList* list_ = nullptr;
    Placeholder* none_ = nullptr;
    bool open_ = false, read_ = false;
};

}  // namespace

std::unique_ptr<Panel> MakeRulesPanel(Services& services, std::shared_ptr<rules::Rules> rules,
                                      std::function<audio::VolumeEndpoint()> find) {
    return std::make_unique<RulesPanel>(services, std::move(rules), std::move(find));
}

}  // namespace soundhud
