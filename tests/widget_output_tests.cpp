#include "widgets/output_widget.h"

#include "check.h"
#include "fake_volume.h"
#include "panel_stage.h"
#include "posted.h"
#include "ui_stage.h"
#include "widgets/frame.h"
#include "widgets/outlines.h"

using namespace soundhud;
using namespace soundhud::widgets;
using audio::DeviceForm;
using ui::Rect;

namespace {

const OutputNow kHeadphones{L"h", L"WH-1000XM5", DeviceForm::Headphones, 50}, kSpeakers{L"s", L"Realtek(R) Audio", DeviceForm::Speakers, 30};

struct Bench {
    const SpeakingIn english{Language::English};
    std::function<void(const OutputNow&)> tell;
    int watching = 0;
    std::unique_ptr<WidgetType> type = MakeOutput([this](std::function<void(const OutputNow&)> changed) {
        tell = std::move(changed);
        ++watching;
        return std::shared_ptr<void>(this, [](Bench* b) { --b->watching; });
    });
    std::unique_ptr<Widget> widget;
    ui::Stage stage{1.0f, {240, 56}};
    ui::Layer* layer = nullptr;
    int changed = 0;

    explicit Bench(const char* settings = "{}") {
        widget = type->Start(type->Complete(json::Parse(settings).value()), Ground::Screen);
        widget->onChanged = [this] { ++changed; };
    }
    ~Bench() {
        if (layer) {
            widget->DestroyView();
            stage.scene.RemoveLayer(*layer);
        }
        widget = nullptr;
    }
    void Look() {
        layer = &stage.Add({0, 0, 240, 56});
        layer->SetRoot<WidgetBody>().SetContent(widget->CreateView(true));
        stage.scene.Layout();
    }
    void Tell(const OutputNow& now) {
        tell(now);
        stage.scene.Layout();
    }
    void Pass(double seconds) {
        for (const double end = stage.time + seconds; stage.time < end - 0.005;) {
            stage.time += 0.01;
            stage.scene.RunTimers();
            if (stage.scene.WantsFrame()) stage.scene.Frame();
            stage.scene.Layout();
        }
    }
    std::wstring Name() { return FindView<OutlinedText>(layer->Root())->Text(); }
    // The sign and the name, and the bar if there is one to be seen.
    bool ShowsBar() { return FindViews<ui::View>(*layer->Root().Children()[0]).size() == 4; }
    bool Rests() { return stage.scene.NextTimer() < 0 && !stage.scene.WantsFrame(); }
};

}  // namespace

TEST(OutputWidgetPutsTheNameBesideOrBelowTheSign) {
    for (const bool ring : {false, true}) {
        const OutputPlan wide = PlanOutput({240, 56}, ring), high = PlanOutput({90, 110}, ring), tiny = PlanOutput({48, 48}, ring);
        CHECK((wide.sign == Rect{0, 0, 56, 56}) && wide.name.x > 56 && std::abs(wide.name.Center().y - 28) < 0.01f && !wide.above);
        CHECK(high.above && high.name.y > high.sign.Bottom() && tiny.name.Empty() && !tiny.sign.Empty());
        CHECK(wide.bar.Empty() == ring && high.bar.Empty() == ring && tiny.bar.Empty() == ring);
        for (float w = 32; w <= 600; w += 11) {
            for (float h = 24; h <= 300; h += 7) {
                const OutputPlan p = PlanOutput({w, h}, ring);
                const Rect room{-0.01f, -0.01f, w + 0.02f, h + 0.02f};
                CHECK(!p.sign.Empty() && room.Contains(p.sign) && (p.name.Empty() || room.Contains(p.name)) && (p.bar.Empty() || room.Contains(p.bar)));
                CHECK(Intersect(p.sign, p.name).Area() < 0.01f && Intersect(p.name, p.bar).Area() < 0.01f && Intersect(p.sign, p.bar).Area() < 0.01f);
            }
        }
    }
}

TEST(OutputWidgetShowsTheNewDeviceAtOnce) {
    Bench b;
    CHECK(b.widget->WantsToFade() && b.watching == 1);  // until it is known
    b.Tell(kHeadphones);
    CHECK(!b.widget->WantsToFade() && b.changed == 1);
    b.Look();
    CHECK(b.Name() == L"WH-1000XM5" && !b.ShowsBar() && b.Rests());
    b.Tell(kSpeakers);
    CHECK(b.Name() == L"Realtek(R) Audio" && !b.stage.scene.WantsFrame());  // nothing on its way there
    CHECK(b.ShowsBar());  // and how loud that one is
    b.Pass(3);
    CHECK(!b.ShowsBar() && b.Rests());
    b.Tell({});
    CHECK(b.Name() == L"No output devices" && b.widget->GetStatus().text == L"No output devices" && b.changed == 2 && !b.ShowsBar() && !b.widget->WantsToFade());
    b.Tell(kHeadphones);
    CHECK(b.Name() == L"WH-1000XM5" && b.widget->GetStatus().text.empty() && b.changed == 3);
}

TEST(OutputWidgetShowsTheVolumeForTwoSecondsWhenItChanges) {
    Bench b;
    b.Tell(kHeadphones);
    b.Look();
    b.Tell(kHeadphones);  // the same once more is no change
    CHECK(!b.ShowsBar() && b.Rests());
    OutputNow louder = kHeadphones;
    louder.percent = 60;
    b.Tell(louder);
    CHECK(b.ShowsBar());
    b.Pass(1.5);
    louder.percent = 61;
    b.Tell(louder);  // two seconds from the last change
    b.Pass(1.9);
    CHECK(b.ShowsBar() && !b.stage.scene.WantsFrame());
    b.Pass(1);
    CHECK(!b.ShowsBar() && b.Rests());
    louder.muted = true;
    b.Tell(louder);
    CHECK(b.ShowsBar());
    b.Pass(3);
    // One that is as loud as it is has nothing to show.
    OutputNow fixed = kSpeakers;
    fixed.percent = -1;
    b.Tell(fixed);
    CHECK(!b.ShowsBar());
}

TEST(OutputWidgetCanShowTheVolumeAlways) {
    Bench b(R"({"always": true})");
    b.Tell(kHeadphones);
    b.Look();
    CHECK(b.ShowsBar() && b.Rests());
    b.Tell(kSpeakers);
    b.Pass(5);
    CHECK(b.ShowsBar() && b.Rests());
    // Turned off it goes, after it has been seen; another colour shows it for as long.
    b.widget->Apply(b.type->Complete({}), Ground::Screen);
    CHECK(b.ShowsBar());
    b.Pass(3);
    CHECK(!b.ShowsBar() && b.Rests());
    b.widget->Apply(b.type->Complete(json::Parse(R"({"colour": "amber"})").value()), Ground::Screen);
    CHECK(b.ShowsBar());
    b.Pass(3);
    b.widget->Apply(b.type->Complete(json::Parse(R"({"colour": "amber"})").value()), Ground::Dark);  // only the background
    CHECK(!b.ShowsBar());
    // As a ring it is round the sign.
    b.widget->Apply(b.type->Complete(json::Parse(R"({"style": "ring", "always": true})").value()), Ground::Screen);
    b.stage.scene.Layout();
    CHECK(!b.ShowsBar() && b.Rests());
}

TEST(OutputWidgetKeepsHowItLooks) {
    Bench b;
    const json::Value usual = b.type->Complete({});
    CHECK(usual[L"style"].AsString() == L"bar" && !usual[L"always"].AsBool(true) && usual[L"colour"].AsString() == L"accent");
    const json::Value odd = b.type->Complete(json::Parse(R"({"style": "cube", "always": true, "later": 1})").value());
    CHECK(odd[L"style"].AsString() == L"bar" && odd[L"always"].AsBool(false) && odd[L"later"].AsInt() == 1);
    CHECK(b.type->Complete(json::Parse(R"({"style": "ring"})").value())[L"style"].AsString() == L"ring");
}

TEST(OutputWidgetHearsOfTheVolumeFromTheDevice) {
    const UiThread ui;
    const auto device = Microsoft::WRL::Make<FakeVolume>();
    OutputNow now;
    int told = 0;
    std::shared_ptr<void> watch = DefaultOutput([device] { return audio::VolumeEndpoint{device, L"Headphones (WH-1000XM5)", DeviceForm::Headphones, L"WH-1000XM5", L"h"}; })(
        [&](const OutputNow& n) { now = n, ++told; });
    CHECK(HandleUntil([&] { return told == 1; }));
    CHECK(now == kHeadphones);
    device->muted = true;
    device->Change(0.7f, GUID{1});
    CHECK(HandleUntil([&] { return told == 2; }));
    CHECK(now.percent == 70 && now.muted);
    device->fixed = true;
    device->Change(1, GUID{1});
    CHECK(HandleUntil([&] { return told == 3; }));
    CHECK(now.percent == -1);
    watch.reset();
    CHECK(LookUntil([&] { return device->Listeners() == 0; }));
}
