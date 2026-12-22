// The waveform as a widget: whom it listens to and for how long, when there is nothing to see, what it says about
// itself, and its part of the settings card. The sound is made up; what becomes of it is in widget_wave_tests.cpp.
#include <windows.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "check.h"
#include "sound_room.h"
#include "ui/controls.h"
#include "ui/scroll.h"
#include "widgets/ink_lines.h"
#include "widgets/wave_miniature.h"
#include "widgets/wave_settings.h"
#include "widgets/wave_view.h"
#include "widgets/waveform.h"

using namespace soundhud;
using namespace soundhud::widgets;
using audio::CaptureSource;
using audio::CaptureState;

namespace {

struct Room : SoundRoom {
    Room() : SoundRoom(MakeWaveform) {}
    json::Value Settings(const WaveSettings& wave = {}) { return SaveWave(wave); }
};

WaveSettings Of(const wchar_t* program) {
    WaveSettings wave;
    wave.sound.program = wave.sound.programName = program;
    return wave;
}

}  // namespace

TEST(WaveformListensToEverythingForAsLongAsItRuns) {
    Room room;
    auto widget = room.type->Start(room.Settings(), Ground::Screen);
    CHECK(room.ears.size() == 1 && room.ears[0]->source.kind == CaptureSource::Kind::DefaultOutput);
    CHECK(room.sessions->Subscribers() == 0);
    widget->Apply(room.Settings({.style = WaveStyle::Line, .smoothing = 0.9f}), Ground::Dark);
    CHECK(room.opened == 1);  // how it looks has nothing to do with it
    widget.reset();
    CHECK(room.ears.empty());
}

TEST(WaveformFollowsAProgramFromProcessToProcess) {
    Room room;
    auto widget = room.type->Start(room.Settings(Of(L"player")), Ground::Screen);
    int told = 0;
    widget->onChanged = [&] { ++told; };
    CHECK(room.ears.empty() && room.sessions->Subscribers() == 1);
    CHECK(widget->GetStatus().text == L"等待播放");
    room.sessions->Play(L"other", 5);
    room.sessions->Tell();
    CHECK(room.ears.empty());

    room.sessions->Play(L"player", 7);
    room.sessions->Tell();
    CHECK(room.ears.size() == 1 && room.ears[0]->source == (CaptureSource{CaptureSource::Kind::Program, {}, 7}));
    CHECK(room.sessions->Subscribers() == 0);  // there is nothing more to learn
    CHECK(told > 0 && widget->GetStatus().text.empty());

    // It exits. What it started is still heard, until there is another process.
    CaptureState ended = room.ears[0]->state;
    ended.ended = true;
    room.Change(*room.ears[0], ended);
    CHECK(room.ears.size() == 1 && room.sessions->Subscribers() == 1);
    CHECK(widget->GetStatus().text == L"等待播放");
    room.sessions->Tell();  // its session is still listed for a moment
    CHECK(room.opened == 1);
    room.sessions->Quit(7);
    room.sessions->Play(L"player", 9);
    room.sessions->Tell();
    CHECK(room.ears.size() == 1 && room.ears[0]->source.pid == 9 && room.sessions->Subscribers() == 0);

    // Another source, and back to everything.
    widget->Apply(room.Settings(Of(L"other")), Ground::Screen);
    CHECK(room.ears.empty() && room.sessions->Subscribers() == 1);
    room.sessions->Tell();
    CHECK(room.ears.size() == 1 && room.ears[0]->source.pid == 5);
    widget->Apply(room.Settings(), Ground::Screen);
    CHECK(room.ears.size() == 1 && room.ears[0]->source.kind == CaptureSource::Kind::DefaultOutput);
    widget->Apply(room.Settings(Of(L"nobody")), Ground::Screen);
    widget.reset();
    CHECK(room.ears.empty() && room.sessions->Subscribers() == 0);
}

// A program that is not there cannot be heard. So nobody is listened to, and only the sessions tell when it is back.
TEST(WaveformStopsListeningOnceAllOfTheProgramHasExited) {
    for (const bool fades : {true, false}) {
        Room room;
        WaveSettings settings = Of(L"player");
        settings.sound.fade = fades;
        room.sessions->Play(L"player", 7);
        auto widget = room.type->Start(room.Settings(settings), Ground::Screen);
        room.sessions->Tell();
        ui::Layer& layer = room.stage.Add({0, 0, 300, 60});
        layer.Root().Insert(0, widget->CreateView(true));
        room.stage.Run(1);
        CHECK(room.ears.size() == 1 && room.sessions->allEnds.size() == 1);

        // It exits, and something that it has started goes on.
        CaptureState ended = room.ears[0]->state;
        ended.ended = true;
        room.sessions->Quit(7);
        room.Change(*room.ears[0], ended);
        room.stage.Run(1);
        CHECK(room.ears.size() == 1 && !widget->WantsToFade() && room.sessions->Subscribers() == 1);

        // That has exited too. What is still to be seen goes its way first.
        room.playing = false;
        room.sessions->QuitAll(7);
        room.stage.Run(0.5);
        CHECK(room.ears.size() == 1);
        room.stage.Run(12);
        CHECK(room.ears.empty() && room.sessions->allEnds.empty() && room.sessions->Subscribers() == 1);
        CHECK(widget->WantsToFade() == fades && widget->GetStatus().text == L"等待播放");
        CHECK(room.stage.Run(2) == 0 && room.stage.scene.NextTimer() < 0);  // nothing is drawn, and nothing looks for sound

        // The overlay opens and closes meanwhile, and then it plays again.
        widget->DestroyView();
        layer.Root().RemoveAll();
        layer.Root().Insert(0, widget->CreateView(true));
        room.stage.Run(1);
        CHECK(room.ears.empty());
        room.playing = true;
        room.sessions->Play(L"player", 9);
        room.sessions->Tell();
        room.stage.Run(1);
        CHECK(room.ears.size() == 1 && room.ears[0]->source.pid == 9 && !widget->WantsToFade() && widget->GetStatus().text.empty());
        CHECK(room.sessions->Subscribers() == 0 && room.sessions->allEnds.size() == 1);
    }
}

TEST(WaveformHearsTheProgramThatIsBackBeforeAllOfItHasGone) {
    Room room;
    room.sessions->Play(L"player", 7);
    auto widget = room.type->Start(room.Settings(Of(L"player")), Ground::Screen);
    room.sessions->Tell();
    ui::Layer& layer = room.stage.Add({0, 0, 300, 60});
    layer.Root().Insert(0, widget->CreateView(true));
    room.stage.Run(0.5);
    CaptureState ended = room.ears[0]->state;
    ended.ended = true;
    room.sessions->Quit(7);
    room.Change(*room.ears[0], ended);
    room.sessions->QuitAll(7);
    // Before the last of it has left the picture.
    room.sessions->Play(L"player", 9);
    room.sessions->Tell();
    room.playing = false;
    room.stage.Run(12);
    CHECK(room.ears.size() == 1 && room.ears[0]->source.pid == 9 && room.sessions->allEnds.contains(9) && !room.sessions->allEnds.contains(7));
    // Another source: nobody waits for anything of the last one.
    widget->Apply(room.Settings(), Ground::Screen);
    CHECK(room.sessions->allEnds.empty() && room.ears.size() == 1);
    // One without a picture has nothing to wait for.
    widget->DestroyView();
    layer.Root().RemoveAll();
    widget->Apply(room.Settings(Of(L"player")), Ground::Screen);
    room.sessions->Tell();
    CHECK(room.ears.size() == 1);
    room.sessions->QuitAll(9);
    CHECK(room.ears.empty() && room.sessions->Subscribers() == 1);
}

TEST(WaveformWantsToFadeInSilenceIfItIsSetTo) {
    Room room;
    auto widget = room.type->Start(room.Settings(), Ground::Screen);
    int told = 0;
    widget->onChanged = [&] { ++told; };
    ui::Layer& layer = room.stage.Add({0, 0, 300, 60});
    layer.Root().Insert(0, widget->CreateView(true));
    room.stage.Run(1);
    CHECK(!widget->WantsToFade() && told == 0);
    room.playing = false;
    room.stage.Run(1.5);
    CHECK(!widget->WantsToFade());
    room.stage.Run(1);
    CHECK(widget->WantsToFade() && told == 1);
    room.stage.Run(1);
    CHECK(room.stage.Run(3) == 0);  // it cannot be seen, and nothing is drawn

    // On the overlay it is still there, and goes on until only silence is left in it.
    widget->DestroyView();
    layer.Root().RemoveAll();
    layer.Root().Insert(0, widget->CreateView(false));
    CHECK(widget->WantsToFade());  // it is as quiet as it was
    room.playing = true;
    room.stage.Run(0.5);
    CHECK(!widget->WantsToFade() && told == 2);
    room.playing = false;
    room.stage.Run(4);
    CHECK(widget->WantsToFade() && room.stage.Run(0.5) > 20);

    widget->Apply(room.Settings({.sound = {.fade = false}}), Ground::Screen);
    CHECK(!widget->WantsToFade() && told == 4);
}

// A window that has faded away has no frames. It has to come back all the same.
TEST(WaveformHearsWithoutFrames) {
    Room room;
    room.playing = false;
    auto widget = room.type->Start(room.Settings(), Ground::Screen);
    ui::Layer& layer = room.stage.Add({0, 0, 300, 60});
    layer.Root().Insert(0, widget->CreateView(true));
    const auto wait = [&](double seconds) {
        for (const double end = room.stage.time + seconds; room.stage.time < end;) {
            room.stage.time += 0.01;
            if (room.stage.scene.NextTimer() == 0) room.stage.scene.RunTimers();
        }
    };
    wait(3);
    CHECK(widget->WantsToFade());
    room.playing = true;
    wait(0.3);
    CHECK(!widget->WantsToFade());
}

// While it listens to a microphone Windows shows its sign for that, and so there has to be something on the screen that it
// belongs to: the widget stays, however quiet it is.
TEST(WaveformListensToTheMicrophoneOnlyWhereItCanBeSeen) {
    Room room;
    auto widget = room.type->Start(room.Settings(), Ground::Screen);
    CHECK(room.ears.size() == 1 && !room.ears[0]->source.FromMicrophone());
    ui::Layer& layer = room.stage.Add({0, 0, 300, 60});
    layer.Root().Insert(0, widget->CreateView(true));
    widget->Apply(room.Settings({.sound = {.microphone = true}}), Ground::Screen);
    CHECK(room.ears.size() == 1 && room.ears[0]->source.kind == CaptureSource::Kind::DefaultInput && room.ears[0]->source.device.empty());
    room.stage.Run(1);
    CHECK(widget->GetStatus().text.empty());
    room.playing = false;  // muted: silence, and nothing to complain of
    room.stage.Run(10);
    CHECK(!widget->WantsToFade() && widget->GetStatus().text.empty() && room.ears.size() == 1);

    const auto says = [&](CaptureState::Kind kind) {
        room.Change(*room.ears[0], {.kind = kind});
        return widget->GetStatus().text;
    };
    CHECK(says(CaptureState::Kind::NoDevice) == L"无麦克风" && says(CaptureState::Kind::InUse) == L"麦克风被独占");
    CHECK(says(CaptureState::Kind::NoPermission) == L"无麦克风权限");
    widget->Apply(room.Settings(), Ground::Screen);
    CHECK(room.ears.size() == 1 && room.ears[0]->source.kind == CaptureSource::Kind::DefaultOutput);
    widget.reset();
    CHECK(room.ears.empty());
}

TEST(WaveformSaysWhyThereIsNothing) {
    Room room;
    auto widget = room.type->Start(room.Settings(), Ground::Screen);
    CHECK(widget->GetStatus().text.empty());  // as long as all is well
    int told = 0;
    widget->onChanged = [&] { ++told; };
    const auto says = [&](CaptureState state, const std::wstring& what, const std::wstring& detail = {}) {
        room.Change(*room.ears[0], std::move(state));
        const Widget::Status now = widget->GetStatus();
        return now.text == what && now.detail == detail;
    };
    CHECK(says({.kind = CaptureState::Kind::NoDevice}, L"无输出设备"));
    CHECK(says({.kind = CaptureState::Kind::InUse}, L"输出设备被独占"));
    CHECK(says({.kind = CaptureState::Kind::Unsupported}, L"此版本 Windows 不支持单个应用"));
    CHECK(says({.kind = CaptureState::Kind::Failed, .error = E_FAIL}, L"无法获取音频", L"错误 0x80004005"));
    CHECK(says({.kind = CaptureState::Kind::Recording, .silenced = true}, L"音频采集被其他应用静音"));
    CHECK(says({.kind = CaptureState::Kind::Recording}, L""));
    CHECK(told == 6);
}

TEST(WaveformIsSetUpOnItsCard) {
    Room room;
    room.sessions->Play(L"b", 2);
    room.sessions->Play(L"a", 1);
    room.sessions->PlaySystemSounds();
    json::Value settings = room.type->Complete(json::Value::Object());
    settings.Set(L"later", 5);  // of a SoundHUD to come
    json::Value last;
    bool done = false;
    int told = 0;
    ui::Layer& layer = room.stage.Add({0, 0, 320, 600});
    auto& card = layer.SetRoot<ui::Column>();
    auto& bar = card.Add<ui::Row>();
    ui::Column &style = card.Add<ui::Column>(), &color = card.Add<ui::Column>(), &background = card.Add<ui::Column>(), &behavior = card.Add<ui::Column>();
    room.type->AddControls({bar, style, color, background, behavior}, settings, [&](const json::Value& now, bool complete) {
        last = now;
        done = complete;
        ++told;
    });
    room.sessions->Tell();
    room.stage.Run(0.1);
    CHECK(told == 0);
    const auto click = [&](const ui::View& v) {
        room.stage.Run(1);
        room.stage.Click(v.WindowBounds().Center());
    };

    // The three styles as they would look, in the colour and the way up that are chosen.
    const auto styles = All<ui::Tile>(style);
    const auto pictures = All<WaveMiniature>(style);
    CHECK(styles.size() == 3 && pictures.size() == 3);
    const auto marked = [&] {
        std::string marks;
        for (const ui::Tile* t : styles) marks += t->GetMark() == ui::Tile::Mark::Selected ? 'x' : '.';
        return marks;
    };
    CHECK(styles[0]->Tip() == L"线条" && pictures[0]->Shown().style == WaveStyle::Line);
    CHECK(styles[1]->Tip() == L"填充" && pictures[1]->Shown().style == WaveStyle::Filled);
    CHECK(styles[2]->Tip() == L"柱状" && pictures[2]->Shown().style == WaveStyle::Bars && marked() == "..x");
    click(*styles[0]);
    CHECK(LoadWave(last).style == WaveStyle::Line && done && marked() == "x.." && last[L"later"].AsInt() == 5);

    const auto inks = All<InkSpot>(color);
    CHECK(inks[0]->Chosen() && inks[0]->Tip() == L"强调色" && inks[1]->Tip() == L"白色");
    click(*inks[1]);
    CHECK(LoadWave(last).sound.inks == Inks{Spot::White} && inks[1]->Chosen() && !inks[0]->Chosen() && pictures[1]->Shown().sound.inks == Inks{Spot::White});
    click(*inks[7]);
    CHECK((LoadWave(last).sound.inks == Inks{Spot::Accent, Spot::Amber}) && inks[7]->Chosen() && !inks[1]->Chosen());
    click(*inks[1]);

    const auto mirrored = All<ui::Toggle>(style), fade = All<ui::Toggle>(behavior);
    CHECK(mirrored.size() == 1 && fade.size() == 1 && background.Children().empty());
    click(*mirrored[0]);
    CHECK(!LoadWave(last).mirrored && LoadWave(last).sound.fade && !pictures[1]->Shown().mirrored);
    click(*fade[0]);
    CHECK(!LoadWave(last).sound.fade);

    const auto sliders = All<ui::Slider>(style);
    CHECK(sliders.size() == 2);
    ui::Call(sliders[1]->onCommit, 0.9f);
    CHECK(ui::Near(LoadWave(last).smoothing, 0.9f) && sliders[1]->Tip() == L"90%");
    ui::Call(sliders[0]->onChange, 0.5f);
    CHECK(!done && LoadWave(last).lineWidth == 4.5f);
    ui::Call(sliders[0]->onCommit, 1.0f);
    CHECK(done);
    // Each change has all the earlier ones in it.
    const WaveSettings now = LoadWave(last);
    CHECK(now.style == WaveStyle::Line && now.sound.inks.ink == Spot::White && !now.mirrored && !now.sound.fade && now.lineWidth == 8 && ui::Near(now.smoothing, 0.9f));

    // Everything, the microphone, a and b: the system sounds are no program that could be listened to.
    auto sources = All<ui::DropDown>(bar);
    CHECK(sources.size() == 1 && sources[0]->Selected() == 0);
    ui::Call(sources[0]->onSelect, 3);
    CHECK(LoadWave(last).sound.program == L"b" && LoadWave(last).sound.programName == L"b" && room.type->Summary(last) == L"b");
    CHECK(sources[0]->Selected() == 3);
    room.sessions->Quit(2);
    room.sessions->Tell();
    CHECK(sources[0]->Selected() == 3);  // still chosen: it waits
    CHECK(fade[0]->Enabled());
    ui::Call(sources[0]->onSelect, 1);
    CHECK(LoadWave(last).sound.microphone && LoadWave(last).sound.program.empty() && room.type->Summary(last) == L"麦克风");
    CHECK(!fade[0]->Enabled());  // it does not go away while it listens to that
    ui::Call(sources[0]->onSelect, 0);
    CHECK(LoadWave(last).sound.program.empty() && !LoadWave(last).sound.microphone && fade[0]->Enabled() && room.type->Summary(last) == L"系统音频");
    layer.Root().RemoveAll();
    CHECK(room.sessions->Subscribers() == 0);
}
