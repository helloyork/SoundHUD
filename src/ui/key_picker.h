// A key in a line of settings: shows which one it is, and takes the next one that is pressed.
//
//   auto& key = line.Add<KeyPicker>();
//   key.pick = [this](auto answer) { return services_.keys.Pick(std::move(answer)); };
//   key.accepts = [](uint32_t vk) { return vk != VK_VOLUME_UP; };  // for those that cannot be it
//   key.onChange = [this](uint32_t vk) { ... };  // 0: the user took it away
//   key.SetKey(vk);
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "ui/controls.h"
#include "ui/scene.h"

namespace soundhud::ui {

// What people call a key, in the language of the moment: "Right Ctrl", 「右 Ctrl」. Empty for 0.
std::wstring KeyText(uint32_t key);

// Shows the key or "None". A click makes it say "Press a key", and the next key is the new one; Esc, a click or 10 s leave
// the old one. A small button takes the key away. As wide as its texts, so that asking does not move what is beside it.
class KeyPicker : public Pressable {
public:
    explicit KeyPicker(uint32_t key = 0);

    void SetKey(uint32_t key);  // a Windows virtual-key code; 0: none
    uint32_t Key() const { return key_; }
    const std::wstring& Text() const { return text_.Text(); }  // what it says

    // How the next key is asked for, which is Keys::Pick (features/feature.h): `answer` is called once, with 0 for none, and
    // not any more once what comes back has been let go of. Null comes back when nobody can be asked.
    std::function<std::shared_ptr<void>(std::function<void(uint32_t key)> answer)> pick;
    std::function<void(uint32_t key)> onChange;
    // Which keys can be chosen; without it, all of them. After another one it says "Not available" for a moment and goes on
    // asking.
    std::function<bool(uint32_t key)> accepts;

    void Ask();  // what a click does
    bool Asking() const { return asking_ != nullptr; }

protected:
    Size OnMeasure(Size available) override;
    void OnLayout() override;
    void Paint(Canvas& canvas) override;
    void OnPress(const PointerEvent& e) override;
    void OnClick() override;
    void OnReset() override;

private:
    void Answer(uint32_t key);
    void Choose(uint32_t key);
    void Show();
    void Forget();

    uint32_t key_;
    TextBlock text_;
    IconButton* clear_;
    std::shared_ptr<void> asking_;
    Scene::Timer refused_ = 0;  // while it says that the last key cannot be it
    double answered_ = -1;    // when it was last told that there is no key
    bool endsAsking_ = false;  // the press that is going on was made while it asked
};

}  // namespace soundhud::ui
