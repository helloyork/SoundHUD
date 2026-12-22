#include "ui/key_picker.h"

#include <windows.h>

#include <algorithm>
#include <utility>

#include "core/tr.h"
#include "ui/canvas.h"
#include "wheel/keys.h"

namespace soundhud::ui {

namespace {

constexpr wchar_t kCancel = 0xE711;
constexpr float kTextLeft = 12, kTextRight = 34;  // round the text; the button is in the room on the right
constexpr float kClear = 28;
constexpr double kSameClick = 0.1, kRefusal = 1.5;

}  // namespace

std::wstring KeyText(uint32_t key) {
    switch (key) {
    case VK_LCONTROL: return Tr(Str::LeftKey, L"Ctrl");
    case VK_RCONTROL: return Tr(Str::RightKey, L"Ctrl");
    case VK_LMENU: return Tr(Str::LeftKey, L"Alt");
    case VK_RMENU: return Tr(Str::RightKey, L"Alt");
    case VK_LSHIFT: return Tr(Str::LeftKey, L"Shift");
    case VK_RSHIFT: return Tr(Str::RightKey, L"Shift");
    case VK_LWIN: return Tr(Str::LeftKey, L"Win");
    case VK_RWIN: return Tr(Str::RightKey, L"Win");
    case VK_SPACE: return Tr(Str::SpaceKey);
    case VK_VOLUME_UP: return Tr(Str::VolumeUpKey);
    case VK_VOLUME_DOWN: return Tr(Str::VolumeDownKey);
    case VK_VOLUME_MUTE: return Tr(Str::VolumeMuteKey);
    }
    // The others are called what is printed on them, or have nothing but their number.
    const std::wstring name = wheel::KeyName(key);
    return name.starts_with(L"0x") ? Tr(Str::KeyNumber, name) : name;
}

KeyPicker::KeyPicker(uint32_t key) : key_(key), clear_(&Add<IconButton>(kCancel, 10.0f)) {
    clear_->SetQuiet(true);
    clear_->SetTip(Tr(Str::ClearKey));
    clear_->onClick = [this] { Choose(0); };
    Show();
}

void KeyPicker::SetKey(uint32_t key) {
    if (key == key_) return;
    key_ = key;
    Show();
}

// What it says, and whether there is something to take away.
void KeyPicker::Show() {
    text_ = TextBlock(Asking() ? Tr(refused_ ? Str::KeyNotAvailable : Str::PressAKey) : key_ ? KeyText(key_) : Tr(Str::NoKey), TextStyle::Body);
    clear_->SetVisible(key_ && !Asking());
    Invalidate();
    InvalidateLayout();
}

void KeyPicker::Forget() {
    if (Scene* scene = GetScene()) scene->Cancel(refused_);
    refused_ = 0;
}

void KeyPicker::Ask() {
    if (!pick) return;
    Forget();
    asking_ = pick([this](uint32_t key) { Answer(key); });
    Show();
}

void KeyPicker::Answer(uint32_t key) {
    KeepRemoved keep;  // this comes from outside of the scene, and onChange may remove anything
    asking_ = nullptr;
    Forget();
    Scene* scene = GetScene();
    if (key && scene && accepts && !accepts(key)) {
        asking_ = pick([this](uint32_t next) { Answer(next); });
        if (Asking())
            refused_ = scene->After(kRefusal, [this] {
                refused_ = 0;
                Show();
            });
        return Show();
    }
    if (!key) answered_ = Now();
    Show();
    if (key) Choose(key);
}

void KeyPicker::Choose(uint32_t key) {
    if (key == key_) return;
    SetKey(key);
    Call(onChange, key);
}

void KeyPicker::OnPress(const PointerEvent& e) {
    Pressable::OnPress(e);
    // A click while it asks is a no, like a click anywhere else. Whoever was asked sees the mouse too, and may have
    // said so a moment before this comes; the click is the same.
    endsAsking_ = Asking() || (answered_ >= 0 && Now() - answered_ < kSameClick);
    if (!Asking()) return;
    asking_ = nullptr;
    Forget();
    Show();
}

void KeyPicker::OnClick() {
    if (!std::exchange(endsAsking_, false)) Ask();
}

void KeyPicker::OnReset() {
    Pressable::OnReset();
    Forget();
    if (!Asking()) return;
    asking_ = nullptr;
    Show();
}

Size KeyPicker::OnMeasure(Size available) {
    float widest = text_.Measure(kUnbounded).w;
    for (const Str other : {Str::PressAKey, Str::NoKey, Str::KeyNotAvailable}) {
        if (other == Str::KeyNotAvailable && !accepts) continue;
        TextBlock t(Tr(other), TextStyle::Body);
        widest = std::max(widest, t.Measure(kUnbounded).w);
    }
    return {std::min(available.w, widest + kTextLeft + kTextRight), theme::kControlHeight};
}

void KeyPicker::OnLayout() {
    const float inset = (Bounds().h - kClear) / 2;
    clear_->Arrange({Bounds().w - inset - kClear, inset, kClear, kClear});
}

void KeyPicker::Paint(Canvas& canvas) {
    const Rect r = LocalBounds();
    const theme::Surfaces& s = theme::Surface();
    canvas.Fill(r, theme::kRadiusControl, Asking() ? s.controlPress : Surface(s.control, s.controlHover, s.controlPress));
    // The next key goes here: that is on, and so in the accent.
    if (Asking()) canvas.Border(r, theme::kRadiusControl, theme::Accent().bright);
    canvas.Text(text_, {kTextLeft, (r.h - LineHeight(TextStyle::Body)) / 2}, r.w - kTextLeft - (clear_->Visible() ? kTextRight : kTextLeft),
                refused_ || (!key_ && !Asking()) ? theme::kTextDim : theme::kText);
}

}  // namespace soundhud::ui
