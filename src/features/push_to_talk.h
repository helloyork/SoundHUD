// The key of push to talk: when the microphone is to be open because of it. What that does to the microphone is in
// microphone.h.
//
// It is to be open from the press on until 200 ms after the release, so that the end of a word is not cut off. The key
// is not taken from anybody: the program in front gets it as ever.
//
// settings.json: mic.pushToTalk is the key, as wheel/keys.h names it ("rctrl", "f13"). Nothing, or "", is none.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "features/feature.h"

namespace soundhud {

// Calls `then` on the UI thread after so many seconds, for as long as the result is kept. Tests have a clock of their own.
using After = std::function<std::shared_ptr<void>(double seconds, std::function<void()> then)>;
After WindowsAfter();

class PushToTalk {
public:
    static constexpr double kTail = 0.2;  // seconds

    // `changed` is told when Open() is another. It may call SetKey.
    PushToTalk(Keys& keys, After after, std::function<void(bool open)> changed)
        : keys_(keys), after_(std::move(after)), changed_(std::move(changed)) {}

    // 0 for none: then nothing is asked of the keyboard. If the key before is held, that ends here.
    void SetKey(uint32_t key);
    uint32_t Key() const { return key_; }
    bool Open() const { return open_; }

    // The volume keys cannot be held for this: SoundHUD may take them for itself, and then nobody hears them.
    static bool CanBe(uint32_t key);

private:
    void OnKey(bool down);
    void Set(bool open);

    Keys& keys_;
    const After after_;
    const std::function<void(bool)> changed_;
    uint32_t key_ = 0;
    Keys::Listening hold_;
    bool open_ = false;
    std::shared_ptr<void> tail_;
};

// settings.json. A key that it names and that is none, or cannot be one, is 0, and `wrong` gets what is written there.
uint32_t ReadTalkKey(const Store& settings, std::wstring* wrong = nullptr);
void WriteTalkKey(Store& settings, uint32_t key);

}  // namespace soundhud
