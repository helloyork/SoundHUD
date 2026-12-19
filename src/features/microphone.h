// The microphone: whether others can hear it, and which one it is. One object for everything that shows or changes that:
// the sectors, the panel (panels/mic_panel.h), the widget (widgets/microphone.h) and the voice memo (memo.h).
//
// Muting mutes every recording device, for every program; see audio/mic_mute.h. What SoundHUD has muted is in state.json
// before it is muted. A mute that was asked for stays when SoundHUD exits: whoever asked knows of it, and Windows shows it.
//
// With a key for push to talk (push_to_talk.h), the microphone is muted except while that is held. Muting by hand goes on
// top of that: then the key does nothing. When there is no key any more, when SoundHUD exits or Windows signs off, the
// microphone is as it was before.
//
// When SoundHUD is killed, or crashes, the microphone stays as it is at that moment, and nothing of SoundHUD is there to change
// it or to say so: muted if the key was not held, and open if it was. state.json has had what is owed since before it was
// opened. The next start, normally at the next sign-in, mutes it at once until the key is held; or, if push to talk has been
// switched off meanwhile, makes it what it was before push to talk, and says so if that is a change.
//
// Nobody is fought over it. When somebody else opens the microphone, it is open and that is shown and said; the next
// release of the key mutes it again.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "audio/mic_mute.h"
#include "features/feature.h"
#include "features/output.h"
#include "features/push_to_talk.h"

namespace soundhud {

inline constexpr wchar_t kMicGlyph = 0xE720, kMicOffGlyph = 0xEC54;  // Microphone, MicOff

// The recording devices, switched between as those for playback: with what is said about it, and input.skip. UI thread
// only.
inline constexpr DeviceWords kInputWords{L"input", Str::WheelInput, Str::NoMicrophone, Str::NoMicrophone, kMicGlyph};
std::shared_ptr<OutputSystem> WindowsInputs();
class Inputs : public Outputs {
public:
    explicit Inputs(Services& services, std::shared_ptr<OutputSystem> system = WindowsInputs())
        : Outputs(services, std::move(system), kInputWords) {}
};

// UI thread only. Where mmdeviceapi.h is included, outside of this namespace, write soundhud::Microphone: that has a
// Microphone for everybody.
class Microphone {
public:
    enum class State {
        Unknown,  // not looked up yet, or nobody wants to know: see Watch
        None,     // there is no microphone
        Open,     // whoever records hears it
        Muted,    // until somebody opens it. Not only by SoundHUD
        Waiting,  // muted until the key of push to talk is held
        Talking,  // it is held
    };
    struct Parts {
        std::shared_ptr<audio::MicSystem> mics;
        After after;
    };
    Microphone(Services& services, Parts parts);
    ~Microphone();
    Microphone(const Microphone&) = delete;
    Microphone& operator=(const Microphone&) = delete;

    State Now() const;
    // Whether whoever records the default one gets nothing but silence. That can be while others are open, and Now() is Open.
    bool Silent() const;
    // Keeps Now() current for as long as the result is kept, and calls `changed` when it is known and each time it or
    // Silent() is another, whoever changed it. `changed` may do anything.
    [[nodiscard]] std::shared_ptr<void> Watch(std::function<void()> changed);
    // Calls `then` as soon as Now() is known: at once if it is, and otherwise some milliseconds later.
    void WhenKnown(std::function<void()> then);

    // Mutes it by hand, or takes that back: with a key for push to talk, it waits for that then. Says nothing; `done` hears
    // what came of it, before this returns if Now() is known.
    void SetMuted(bool muted, std::function<void(audio::MicOutcome)> done = {});
    // Mutes it for somebody who takes that back with GiveBack, and wants everything as it was before then. A device that was
    // muted earlier stays muted, whoever did that; also the default one, which SetMuted(false) would open.
    void MuteForNow(std::function<void(audio::MicOutcome)> done = {});
    void GiveBack(std::function<void(audio::MicOutcome)> done = {});
    // The mute that is on, whoever has asked for it, is from here on one that GiveBack takes back.
    void BecomesForNow();
    // Opens it as SetMuted(false) does, for a while. Whoever asks for it mutes it again in the end, and calls Return: then
    // what somebody had muted before is theirs again, and is not opened by a later GiveBack.
    void Lend(std::function<void(audio::MicOutcome)> done = {});
    void Return();
    // The same for whoever has asked for a mute that is over, because somebody else has opened one of the devices: the others
    // are open again as well. Nothing while a mute is on, or a key for push to talk is to mute them all again.
    void GiveBackRest();
    // Whichever of the two it is not, and says what came of it on the monitor of `window`.
    void Toggle(HWND window);
    // Says that it is muted; or why nothing could be muted or opened, if that is so.
    void SayMuted(HWND window);
    void SayIfNot(bool muted, audio::MicOutcome outcome, HWND window);

    uint32_t TalkKey() const { return talk_.Key(); }
    // Writes it to settings.json, and begins or ends push to talk. Nothing happens for a key that PushToTalk::CanBe refuses.
    void SetTalkKey(uint32_t key);

    // SoundHUD exits: what push to talk has muted is open again, and nothing happens from then on. The services may go
    // afterwards.
    void Close();

private:
    void Set(bool muted, bool byHand, std::function<void(audio::MicOutcome)> done);
    void Begin();                // push to talk
    void Talk(bool open);        // the key says so
    bool Write(const audio::MicHold& hold);
    void Changed();
    void Follow();
    void Tell();
    void Settle();
    std::vector<std::wstring> Defaults() const;
    void Say(const std::wstring& text, wchar_t glyph, ui::Notice::Tone tone, HWND window);
    // What SoundHUD itself does to the microphones is no news to it.
    template <typename F>
    void Act(F f);

    Services& services_;
    const std::shared_ptr<int> alive_ = std::make_shared<int>();
    PushToTalk talk_;
    bool byHand_ = false;  // with push to talk: muted all the same
    std::unique_ptr<audio::MicMute> mute_;
    std::shared_ptr<void> listening_;  // to mute_, while there is a reason
    int acting_ = 0;
    State last_ = State::Unknown;                                        // what those who watch were told
    bool lastSilent_ = false;
    audio::MicHold::Stage stage_ = audio::MicHold::Stage::Open;          // and how it stood then
    std::vector<std::wstring> defaults_;                                 // those the key has opened
    bool said_ = false;  // that the key does nothing, since it was muted by hand
    std::vector<std::weak_ptr<std::function<void()>>> watchers_;
    std::vector<std::function<void()>> waiting_;  // for Now() to be known
    bool closed_ = false;
};

// The sectors `mic.mute` and `input`, and what they work with, for everybody else. When the last sector of it goes, SoundHUD
// exits, and Close is called.
struct MicrophoneParts {
    std::shared_ptr<Microphone> microphone;
    std::shared_ptr<Inputs> inputs;
};
MicrophoneParts RegisterMicrophone(Services& services, Actions& actions);
// The same over made-up devices, for tests.
MicrophoneParts RegisterMicrophone(Services& services, Actions& actions, Microphone::Parts parts, std::shared_ptr<OutputSystem> inputs);
// Those that RegisterMicrophone has put there.
MicrophoneParts MicrophoneOf(const Actions& actions);

}  // namespace soundhud
