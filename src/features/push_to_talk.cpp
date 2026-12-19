#include "features/push_to_talk.h"

#include <utility>

#include "features/timers_system.h"
#include "wheel/keys.h"

namespace soundhud {

namespace {

constexpr wchar_t kSection[] = L"mic", kKey[] = L"pushToTalk";

}  // namespace

After WindowsAfter() {
    return [system = WindowsTimersSystem()](double seconds, std::function<void()> then) { return system->After(seconds, std::move(then)); };
}

bool PushToTalk::CanBe(uint32_t key) { return key && key != VK_VOLUME_UP && key != VK_VOLUME_DOWN && key != VK_VOLUME_MUTE; }

void PushToTalk::SetKey(uint32_t key) {
    if (key == key_) return;
    // Letting go of it says nothing about a release, so a key that is held ends here.
    hold_.reset();
    key_ = key;
    if (key) hold_ = keys_.Hold(key, [this](bool down) { OnKey(down); });
    tail_.reset();
    Set(false);
}

void PushToTalk::OnKey(bool down) {
    tail_.reset();
    if (down) return Set(true);
    tail_ = after_(kTail, [this] {
        // Kept until here: this is called from it.
        const std::shared_ptr<void> tail = std::exchange(tail_, nullptr);
        Set(false);
    });
}

void PushToTalk::Set(bool open) {
    if (std::exchange(open_, open) != open) changed_(open);
}

uint32_t ReadTalkKey(const Store& settings, std::wstring* wrong) {
    const std::wstring text = settings.Root()[kSection][kKey].AsString();
    if (text.empty()) return 0;
    if (const uint32_t key = wheel::ParseKey(text); PushToTalk::CanBe(key)) return key;
    if (wrong) *wrong = text;
    return 0;
}

void WriteTalkKey(Store& settings, uint32_t key) {
    settings.Section(kSection).Set(kKey, wheel::KeyId(key));
    settings.SaveSoon();
}

}  // namespace soundhud
