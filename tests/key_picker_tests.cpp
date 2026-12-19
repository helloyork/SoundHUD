// The control that shows a key and takes the next one that is pressed, with a keyboard the test presses.
#include <windows.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "core/language.h"
#include "fake_keyboard.h"
#include "ui/key_picker.h"
#include "ui_stage.h"

using namespace soundhud;
using namespace soundhud::ui;

namespace {

struct Bench {
    FakeKeyboard keyboard;
    Stage stage;
    Layer* layer = nullptr;
    KeyPicker* picker = nullptr;
    std::vector<uint32_t> told;

    explicit Bench(uint32_t key = 0) {
        layer = &stage.Add({20, 20, 160, 32});
        picker = &layer->SetRoot<KeyPicker>(key);
        Connect(*picker);
        stage.scene.Layout();
    }
    void Connect(KeyPicker& p) {
        p.pick = [this](auto answer) { return keyboard.keys.Pick(std::move(answer)); };
        p.onChange = [this](uint32_t vk) { told.push_back(vk); };
    }
    void Click() { stage.Click({60, 36}); }
    void ClickClear() { stage.Click({180 - 2 - 14, 36}); }
    bool Says(const wchar_t* text) const { return picker->Text() == text; }
};

}  // namespace

TEST(UiKeyPickerTakesTheNextKey) {
    Bench b;
    CHECK(b.Says(L"无") && !b.picker->Asking());
    b.Click();
    CHECK(b.Says(L"按下按键") && b.picker->Asking() && b.told.empty());
    CHECK(!b.keyboard.Tap(VK_RCONTROL));
    CHECK(b.Says(L"右 Ctrl") && b.picker->Key() == VK_RCONTROL && b.told == std::vector<uint32_t>{VK_RCONTROL});
    CHECK(!b.picker->Asking() && b.keyboard.Tap(VK_RCONTROL));  // it is a key again
    // Another instead of it, and the same once more, which is no change.
    b.Click();
    b.keyboard.Tap('V');
    b.Click();
    b.keyboard.Tap('V');
    CHECK(b.Says(L"V") && !b.picker->Asking() && (b.told == std::vector<uint32_t>{VK_RCONTROL, 'V'}));
    b.picker->SetKey(VK_F13);
    CHECK(b.Says(L"F13") && b.told.size() == 2);
}

TEST(UiKeyPickerKeepsItsKeyWhenThereIsNoAnswer) {
    Bench b(VK_CAPITAL);
    CHECK(b.Says(L"Caps Lock"));
    b.Click();
    b.keyboard.Tap(VK_ESCAPE);
    CHECK(b.Says(L"Caps Lock") && !b.picker->Asking());
    b.Click();
    b.keyboard.Wait(11000);
    CHECK(b.Says(L"Caps Lock") && !b.picker->Asking() && b.told.empty());
}

TEST(UiKeyPickerIsClosedByAClickOnIt) {
    Bench b(VK_CAPITAL);
    b.Click();
    CHECK(b.picker->Asking());
    b.Click();
    CHECK(!b.picker->Asking() && b.Says(L"Caps Lock") && b.keyboard.Tap('A') && b.told.empty());
    // The hook sees that click too, and can be the first to say so. It is one click, not a no and a new question.
    b.stage.Run(1);
    b.Click();
    b.keyboard.Click();
    b.keyboard.Wait(50);
    CHECK(!b.picker->Asking());
    b.stage.time += 0.02;
    b.Click();
    CHECK(!b.picker->Asking());
    b.stage.Run(1);
    b.Click();
    CHECK(b.picker->Asking());
}

TEST(UiKeyPickerClearsWithItsButton) {
    Bench b(VK_RCONTROL);
    b.ClickClear();
    CHECK(b.Says(L"无") && b.picker->Key() == 0 && b.told == std::vector<uint32_t>{0} && !b.picker->Asking());
    b.ClickClear();  // the button is gone, and this is a click on the rest of it
    CHECK(b.picker->Asking() && b.told.size() == 1);
    b.ClickClear();
    CHECK(!b.picker->Asking());
}

// Whatever takes the control away ends the question: the next key must not be caught by something nobody sees.
TEST(UiKeyPickerAsksNoLongerThanItIsThere) {
    for (int how = 0; how < 4; ++how) {
        Bench b(VK_CAPITAL);
        b.Click();
        CHECK(b.keyboard.tracker.Picking());
        if (how == 0) b.stage.scene.RemoveLayer(*b.layer);
        if (how == 1) b.picker->SetVisible(false);
        if (how == 2) b.picker->SetEnabled(false);
        if (how == 3) b.layer->SetRoot<View>();
        CHECK(!b.keyboard.tracker.Picking() && b.keyboard.Tap('A') && b.told.empty());
        if (how == 1 || how == 2) CHECK(b.Says(L"Caps Lock"));
    }
    // And when it goes from its own callback.
    Bench b;
    b.picker->onChange = [&](uint32_t) { b.layer->SetRoot<View>(); };
    b.Click();
    b.keyboard.Tap('V');
    b.stage.Run(1);
    CHECK(b.stage.Still() && b.keyboard.Tap('V'));
}

TEST(UiKeyPickerOfTwoTheLastOneAsks) {
    Bench b;
    Layer& second = b.stage.Add({20, 80, 160, 32});
    KeyPicker& other = second.SetRoot<KeyPicker>(uint32_t('B'));
    b.Connect(other);
    b.stage.scene.Layout();
    b.Click();
    b.stage.Click({60, 96});
    CHECK(!b.picker->Asking() && other.Asking());
    b.keyboard.Tap('V');
    CHECK(other.Key() == 'V' && b.picker->Key() == 0);
}

TEST(UiKeyPickerKeepsItsWidthWhileItAsks) {
    SpeakingIn english(Language::English);
    KeyPicker p(uint32_t('V'));
    const float width = p.Measure({kUnbounded, kUnbounded}).w;
    p.SetKey(0);
    CHECK(p.Measure({kUnbounded, kUnbounded}).w == width && p.Text() == L"None");
    p.pick = [](auto) { return std::make_shared<int>(); };
    p.Ask();
    CHECK(p.Measure({kUnbounded, kUnbounded}).w == width && p.Text() == L"Press a key");
    // Where nobody can be asked, it does not pretend.
    KeyPicker alone(uint32_t('V'));
    alone.Ask();
    CHECK(!alone.Asking() && alone.Text() == L"V");
    alone.pick = [](auto answer) { return NoKeys().Pick(std::move(answer)); };
    alone.Ask();
    CHECK(!alone.Asking() && alone.Text() == L"V");
}

TEST(UiKeysAreCalledWhatPeopleCallThem) {
    CHECK(KeyText(VK_RCONTROL) == L"右 Ctrl" && KeyText(VK_LWIN) == L"左 Win" && KeyText(VK_SPACE) == L"空格" && KeyText(VK_VOLUME_UP) == L"音量增大");
    CHECK(KeyText('V') == L"V" && KeyText(VK_F13) == L"F13" && KeyText(VK_CAPITAL) == L"Caps Lock" && KeyText(0).empty());
    CHECK(KeyText(0x88) == L"按键 0x88");
    SpeakingIn english(Language::English);
    CHECK(KeyText(VK_RCONTROL) == L"Right Ctrl" && KeyText(VK_LSHIFT) == L"Left Shift" && KeyText(VK_SPACE) == L"Space" && KeyText(0x88) == L"Key 0x88");
}

TEST(UiKeyPickerRefusesSomeKeysAndGoesOnAsking) {
    Bench b(VK_CAPITAL);
    b.picker->accepts = [](uint32_t key) { return key != VK_VOLUME_UP; };
    b.Click();
    CHECK(!b.keyboard.Tap(VK_VOLUME_UP));
    CHECK(b.Says(L"不可用") && b.picker->Asking() && b.told.empty() && b.picker->Key() == VK_CAPITAL);
    b.stage.Run(1.6);
    CHECK(b.Says(L"按下按键") && b.picker->Asking());
    // Twice, and then one that can be it, before it has said its say.
    b.keyboard.Tap(VK_VOLUME_UP);
    b.keyboard.Tap(VK_VOLUME_UP);
    CHECK(b.Says(L"不可用"));
    b.keyboard.Tap('V');
    CHECK(b.Says(L"V") && !b.picker->Asking() && b.told == std::vector<uint32_t>{'V'});
    b.stage.Run(2);
    CHECK(b.Says(L"V"));
    // None after one that cannot be it leaves the old one.
    b.Click();
    b.keyboard.Tap(VK_VOLUME_UP);
    b.keyboard.Tap(VK_ESCAPE);
    CHECK(b.Says(L"V") && !b.picker->Asking() && b.told.size() == 1);
}
