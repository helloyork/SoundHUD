#include "widgets/microphone.h"

#include "check.h"
#include "fake_keyboard.h"
#include "microphone_at.h"
#include "panel_stage.h"
#include "posted.h"
#include "ui/picture.h"
#include "ui_stage.h"
#include "widgets/frame.h"

using namespace soundhud;
using namespace soundhud::widgets;
using State = MicrophoneAt::State;

namespace {

struct Bench {
    const UiThread ui;
    const SpeakingIn english{Language::English};
    Surroundings around;
    FakeKeyboard keyboard;
    Services services{.settings = around.settings, .state = around.state, .notices = around.notices, .shell = around.shell, .keys = keyboard.keys};
    MicrophoneAt at{services, around.state};
    std::shared_ptr<FakeSessions> recording = std::make_shared<FakeSessions>();
    std::unique_ptr<WidgetType> type;
    std::unique_ptr<Widget> widget;
    ui::Stage stage{1.0f, {136, 48}};
    ui::Layer* layer = nullptr;
    int changed = 0;

    explicit Bench(const wchar_t* show, uint32_t key = 0) {
        at.Start(key);
        type = MakeMicrophone(at.microphone, std::make_shared<audio::Recorders>(recording));
        json::Value settings = json::Value::Object();
        settings.Set(L"show", show);
        widget = type->Start(type->Complete(settings), Ground::Screen);
        widget->onChanged = [this] { ++changed; };
        CHECK(LookUntil([&] { return at.Now() != State::Unknown; }));
        recording->Pump();
        recording->Tell();
    }
    ~Bench() {
        if (layer) {
            widget->DestroyView();
            stage.scene.RemoveLayer(*layer);
        }
        widget = nullptr;
    }
    void Look() {
        layer = &stage.Add({0, 0, 136, 48});
        layer->SetRoot<WidgetBody>().SetContent(widget->CreateView(true));
        stage.scene.Layout();
    }
    void Record(const wchar_t* name, DWORD pid) {
        recording->Play(std::wstring(L"C:\\") + name + L".exe", pid, L"headset");
        recording->Tell();
    }
};

}  // namespace

TEST(MicrophoneWidgetIsAlwaysThereIfThatIsWanted) {
    Bench b(L"always");
    CHECK(!b.widget->WantsToFade() && b.widget->GetStatus().text.empty());
    b.at.microphone->SetMuted(true);
    CHECK(b.at.Until(State::Muted) && !b.widget->WantsToFade());
    b.at.microphone->SetMuted(false);
    CHECK(b.at.Until(State::Open));
    b.at.mics->Plug(L"headset", false);
    CHECK(b.at.Until(State::None) && !b.widget->WantsToFade() && b.widget->GetStatus().text == L"No microphone");
}

TEST(MicrophoneWidgetComesWhileSomebodyRecords) {
    Bench b(L"recording");
    CHECK(b.widget->WantsToFade());
    b.Record(L"Chat", 5);
    CHECK(!b.widget->WantsToFade() && b.changed >= 1);
    b.recording->Quit(5);
    b.recording->Tell();
    CHECK(b.widget->WantsToFade());
}

TEST(MicrophoneWidgetComesWhileItIsMuted) {
    Bench b(L"muted", VK_RCONTROL);
    CHECK(b.at.Until(State::Waiting) && !b.widget->WantsToFade());
    b.keyboard.Press(VK_RCONTROL);
    CHECK(b.at.Now() == State::Talking && b.widget->WantsToFade());
    b.at.microphone->SetMuted(true);
    CHECK(b.at.Now() == State::Muted && !b.widget->WantsToFade());
}

TEST(MicrophoneWidgetShowsAsManyIconsAsThereIsRoomFor) {
    CHECK(IconsBeside({48, 48}) == 0 && IconsBeside({70, 48}) == 0 && IconsBeside({90, 48}) == 1 && IconsBeside({136, 48}) == 2 && IconsBeside({0, 0}) == 0);
    Bench b(L"always");
    b.Look();
    CHECK(FindViews<ui::Picture>(b.layer->Root()).empty());
    for (DWORD i = 0; i < 4; ++i) b.Record((L"App" + std::to_wstring(i)).c_str(), 5 + i);
    b.stage.scene.Layout();
    CHECK(FindViews<ui::Picture>(b.layer->Root()).size() == 2);
}

TEST(MicrophoneWidgetKeepsWhenItIsShown) {
    Bench b(L"muted");
    CHECK(b.type->Complete({})[L"show"].AsString() == L"always");
    json::Value odd = json::Value::Object();
    odd.Set(L"show", L"sometimes");
    odd.Set(L"later", 1);
    const json::Value whole = b.type->Complete(odd);
    CHECK(whole[L"show"].AsString() == L"always" && whole[L"later"].AsInt() == 1);
    CHECK(b.type->Summary(whole) == L"Microphone");
    odd.Set(L"show", L"muted");
    CHECK(b.type->Summary(b.type->Complete(odd)) == L"While muted");
}
