// The spectrum, the oscilloscope and the level meter as widgets: that each listens, draws while there is something to see and
// rests otherwise, and has on its card what it can be set to and nothing else. What all of them have in common is in
// widget_waveform_tests.cpp.
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "sound_room.h"
#include "ui/controls.h"
#include "widgets/meter_widget.h"
#include "widgets/scope_widget.h"
#include "widgets/setting_lines.h"
#include "widgets/spectrum_widget.h"

using namespace soundhud;
using namespace soundhud::widgets;
using audio::CaptureSource;

namespace {

constexpr SoundRoom::Maker* kMakers[] = {MakeSpectrum, MakeScope, MakeMeter};

// Its part of a settings card, and what that has said last.
struct Card {
    SoundRoom& room;
    json::Value last;
    bool done = false;
    ui::Layer& layer;
    ui::Column *look, *features, *hiding;

    Card(SoundRoom& room, const json::Value& settings) : room(room), last(settings), layer(room.stage.Add({0, 0, 320, 600})) {
        auto& all = layer.SetRoot<ui::Column>();
        look = &all.Add<ui::Column>(), features = &all.Add<ui::Column>(), hiding = &all.Add<ui::Column>();
        room.type->AddControls({*look, *features, *hiding}, settings, [this](const json::Value& now, bool complete) {
            last = now;
            done = complete;
        });
        room.sessions->Tell();
        room.stage.Run(0.1);
    }
    void Click(const ui::View& v) {
        room.stage.Run(1);
        room.stage.Click(v.WindowBounds().Center());
    }
    // The names of the lines that are there.
    std::wstring Lines() const {
        std::wstring names;
        for (const ui::Column* part : {look, features, hiding})
            for (const auto& line : part->Children())
                if (const auto labels = All<ui::Label>(*line); line->Visible() && !labels.empty()) names += labels.front()->Text() + L" ";
        return names;
    }
};

}  // namespace

TEST(VisualsDrawWhileThereIsSoundAndRestInSilence) {
    for (SoundRoom::Maker* make : kMakers) {
        SoundRoom room(make);
        auto widget = room.type->Start(room.type->Complete(json::Value::Object()), false);
        CHECK(room.ears.size() == 1 && room.ears[0]->source.kind == CaptureSource::Kind::DefaultOutput);
        ui::Layer& layer = room.stage.Add({0, 0, 320, 120});
        layer.Root().Insert(0, widget->CreateView(false));
        CHECK(room.stage.Run(1) > 50 && !widget->WantsToFade());
        // Off the overlay and on it, while there is sound.
        widget->DestroyView();
        layer.Root().RemoveAll();
        layer.Root().Insert(0, widget->CreateView(true));
        CHECK(room.stage.Run(1) > 50);
        room.playing = false;
        room.stage.Run(2.3);
        CHECK(widget->WantsToFade());
        room.stage.Run(4);
        CHECK(room.stage.Run(5) == 0);  // nothing is drawn any more
        room.playing = true;
        room.stage.Run(0.5);
        CHECK(!widget->WantsToFade() && room.stage.Run(1) > 50);
        widget.reset();
        CHECK(room.ears.empty());
    }
}

// On the overlay it does not go away, and stands still when there is nothing left to fall.
TEST(VisualsStandStillInSilenceOnTheOverlay) {
    for (SoundRoom::Maker* make : kMakers) {
        SoundRoom room(make);
        auto widget = room.type->Start(room.type->Complete(json::Value::Object()), true);
        room.stage.Add({0, 0, 60, 200}).Root().Insert(0, widget->CreateView(false));
        room.stage.Run(1);
        room.playing = false;
        room.stage.Run(6);
        CHECK(room.stage.Run(5) == 0 && !room.stage.scene.WantsFrame());
    }
}

TEST(VisualsHaveAMicrophoneOnlyWhenItIsChosen) {
    for (SoundRoom::Maker* make : kMakers) {
        SoundRoom room(make);
        const json::Value usual = room.type->Complete(json::Value::Object());
        CHECK(!LoadSound(usual).microphone && room.type->Summary(usual) == L"系统音频");
        Card card(room, usual);
        auto sources = All<ui::DropDown>(*card.look);
        CHECK(!sources.empty() && sources[0]->Selected() == 0);
        ui::Call(sources[0]->onSelect, 1);
        CHECK(LoadSound(card.last).microphone && card.done && room.type->Summary(card.last) == L"麦克风");
        auto widget = room.type->Start(card.last, false);
        CHECK(room.ears.size() == 1 && room.ears[0]->source.kind == CaptureSource::Kind::DefaultInput);
        widget.reset();
        card.layer.Root().RemoveAll();
        CHECK(room.ears.empty() && room.sessions->Subscribers() == 0);
    }
}

TEST(VisualsHaveOnTheirCardsWhatAppliesToThem) {
    {
        SoundRoom room(MakeScope);
        Card card(room, room.type->Complete(json::Value::Object()));
        CHECK(card.Lines() == L"来源 颜色 渐变 粗细 时长 无声时淡出 ");
        const auto sliders = All<ui::Slider>(*card.look);
        CHECK(sliders.size() == 2 && sliders[1]->Tip() == L"20 毫秒");
        ui::Call(sliders[1]->onCommit, 1.0f);
        CHECK(LoadScope(card.last).duration == 50 && sliders[1]->Tip() == L"50 毫秒");
    }
    {
        SoundRoom room(MakeMeter);
        Card card(room, room.type->Complete(json::Value::Object()));
        CHECK(card.Lines() == L"来源 颜色 渐变 无声时淡出 ");
        const auto inks = All<InkSpot>(*card.look);
        CHECK(inks.size() == 11);
        card.Click(*inks[3]);
        card.Click(*inks[7]);
        CHECK((LoadSound(card.last).inks == Inks{Spot::Green, Spot::Amber}));
        card.Click(*inks[10]);
        CHECK(LoadSound(card.last).inks == Inks{Spot::Green});
    }
    SoundRoom room(MakeSpectrum);
    json::Value settings = room.type->Complete(json::Value::Object());
    settings.Set(L"later", 5);
    Card card(room, settings);
    const std::wstring bars = L"来源 颜色 渐变 柱数 平滑 频率轴 镜像 无声时淡出 ", line = L"来源 颜色 渐变 粗细 平滑 频率轴 镜像 无声时淡出 ",
                       halo = L"来源 颜色 渐变 平滑 频率轴 镜像 无声时淡出 ";
    const std::pair<const wchar_t*, SpectrumStyle> all[] = {{L"柱状", SpectrumStyle::Bars}, {L"峰值线", SpectrumStyle::Peaks}, {L"分段", SpectrumStyle::Segments},
                                                            {L"点阵", SpectrumStyle::Dots}, {L"倒影", SpectrumStyle::Reflection}, {L"线条", SpectrumStyle::Line},
                                                            {L"圆环", SpectrumStyle::Ring}, {L"光环", SpectrumStyle::Halo}};
    const auto styles = All<ui::Tile>(*card.look);
    CHECK(styles.size() == std::size(all) && card.Lines() == bars && styles[0]->GetMark() == ui::Tile::Mark::Selected);
    ui::Toggle& mirror = *All<ui::Toggle>(*card.features).front();
    ui::Call(mirror.onChange, true);
    for (size_t i = styles.size(); i-- > 0;) {
        card.Click(*styles[i]);
        const SpectrumSettings now = LoadSpectrum(card.last);
        CHECK(styles[i]->Tip() == all[i].first && now.style == all[i].second && styles[i]->GetMark() == ui::Tile::Mark::Selected);
        CHECK(card.Lines() == (HasBars(now.style) ? bars : HasLine(now.style) ? line : halo));
        // Where it has no meaning it is off and grey, and comes back with the next style.
        CHECK(now.mirrored && mirror.On() == CanMirror(now.style) && mirror.Enabled() == CanMirror(now.style));
    }
    ui::Call(mirror.onChange, false);
    CHECK(!mirror.On() && !LoadSpectrum(card.last).mirrored && card.last[L"later"].AsInt() == 5);
    const auto sliders = All<ui::Slider>(*card.look);
    CHECK(sliders.size() == 3 && sliders[0]->Tip() == L"48");
    ui::Call(sliders[0]->onChange, 0.0f);
    CHECK(!card.done && LoadSpectrum(card.last).bars == 8 && sliders[0]->Tip() == L"8");
    const auto lists = All<ui::DropDown>(*card.look);
    CHECK(lists.size() == 2 && lists[1]->Selected() == 0);
    ui::Call(lists[1]->onSelect, 1);
    CHECK(LoadSpectrum(card.last).axis == FrequencyAxis::Linear && lists[1]->Selected() == 1 && LoadSpectrum(card.last).bars == 8);
}

// With each step of a slider being dragged.
TEST(VisualsCanBeSetUpWhileTheyRun) {
    for (SoundRoom::Maker* make : kMakers) {
        SoundRoom room(make);
        auto widget = room.type->Start(room.type->Complete(json::Value::Object()), false);
        ui::Layer& layer = room.stage.Add({0, 0, 320, 120});
        layer.Root().Insert(0, widget->CreateView(false));
        for (int i = 0; i < 60; ++i) {
            json::Value now = json::Value::Object();
            now.Set(L"bars", 8 + i);
            now.Set(L"duration", 10 + i % 41);
            constexpr const wchar_t* kStyles[] = {L"bars", L"line", L"ring", L"peaks", L"segments", L"halo", L"dots", L"reflection"};
            now.Set(L"style", kStyles[i % std::size(kStyles)]);
            now.Set(L"axis", i % 2 ? L"linear" : L"logarithmic");
            now.Set(L"smoothing", i / 60.0);
            now.Set(L"gradient", i % 5 ? L"green" : L"none");
            widget->Apply(room.type->Complete(now), i % 7 == 0);
            layer.SetBounds({0, 0, 40.0f + 5 * i, 140.0f - 2 * i});
            room.stage.Run(1.0 / 60);
        }
        CHECK(room.opened == 1);  // none of that has to do with whom it listens to
    }
}
