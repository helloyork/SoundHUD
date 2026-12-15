// Scenes, the microphone's own mute, push to talk and whoever else mutes or opens a single device, in any order. The one thing
// that may never happen: that a microphone is open in the end which nobody wants open. And where nobody has touched any of
// them, each is as it was.
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "check.h"
#include "scenes_bench.h"

using namespace mixbar;

namespace {

constexpr uint32_t kTalkKey = VK_RCONTROL;
const wchar_t* const kMics[] = {L"headset", L"desk", L"camera"};  // the first one is the default one

enum class Do { Night, Party, Quiet, Off, Toggle, OpenOne, MuteOne, Key, NoKey, Press, Release, Restart, Update, kCount };
const char* const kNames[] = {"Night", "Party", "Quiet", "Off", "Toggle", "OpenOne", "MuteOne", "Key", "NoKey", "Press", "Release", "Restart", "Update"};

struct Step {
    Do what{};
    unsigned which = 0;
};
struct Story {
    std::vector<bool> muted;  // at first, as in kMics
    std::vector<Step> steps;
};

bool ByHand(Do what) { return what == Do::Toggle || what == Do::OpenOne || what == Do::MuteOne || what == Do::Update; }

Story Invent(unsigned seed, bool byHand) {
    std::mt19937 random(seed);
    Story story;
    for (size_t i = 0; i < std::size(kMics); ++i) story.muted.push_back(random() % 3 != 0);
    const size_t length = 3 + random() % 10;
    while (story.steps.size() < length) {
        const Step step{static_cast<Do>(random() % static_cast<int>(Do::kCount)), random() % 3};
        if (byHand || !ByHand(step.what)) story.steps.push_back(step);
    }
    return story;
}

class Teller {
public:
    explicit Teller(const Story& story) {
        b.at.Exit();
        b.at.mics->Add(L"camera");
        for (size_t i = 0; i < std::size(kMics); ++i) {
            b.at.mics->ByHand(kMics[i], story.muted[i]);
            wanted_[kMics[i]] = !story.muted[i];
        }
        b.at.Start();
        Run();
    }

    void Tell(const Step& step) {
        mixbar::Microphone& microphone = *b.at.microphone.microphone;
        switch (step.what) {
        case Do::Night: b.scenes().TurnOn(L"night", kWindow); break;
        case Do::Party: b.scenes().TurnOn(L"party", kWindow); break;
        case Do::Quiet: b.scenes().TurnOn(L"quiet", kWindow); break;
        case Do::Off: b.scenes().TurnOff(kWindow); break;
        case Do::Toggle: {
            const bool mute = microphone.Now() != mixbar::Microphone::State::Muted;
            microphone.SetMuted(mute);
            for (auto& [id, blocked] : blocked_) blocked = mute;
            // Whoever opens it from here wants the default one open; with a key, only that the key works.
            if (!mute && !microphone.TalkKey())
                for (const auto& [id, one] : b.at.mics->all)
                    if (one.main) wanted_[id] = true;
            break;
        }
        case Do::OpenOne:
        case Do::MuteOne: {
            const wchar_t* id = kMics[step.which];
            const bool mute = step.what == Do::MuteOne;
            if (b.at.mics->Muted(id) == mute) break;
            b.at.mics->ByHand(id, mute);
            wanted_[id] = !mute;
            if (!mute) blocked_[id] = false;
            break;
        }
        case Do::Key: microphone.SetTalkKey(kTalkKey); break;
        case Do::NoKey: microphone.SetTalkKey(0); break;
        case Do::Press: b.keyboard.Press(kTalkKey); break;
        case Do::Release: b.keyboard.Release(kTalkKey); break;
        case Do::Restart:
            b.at.Exit();
            b.at.Start();
            break;
        case Do::Update:
            if (b.scenes().On().empty()) break;
            b.scenes().Update(b.scenes().On());
            // Muted by hand, and then made part of the scene: so it goes with that.
            if (b.scenes().On() != L"quiet")
                for (auto& [id, blocked] : blocked_) blocked = false;
            break;
        case Do::kCount: break;
        }
        Run();
        told_ += std::string("      ") + kNames[static_cast<int>(step.what)] + " " + std::to_string(step.which) + ":";
        for (const wchar_t* id : kMics) told_ += " " + Narrow(id) + (b.at.mics->Muted(id) ? " muted" : " open") + (Wanted(id) ? " (wanted open)" : "");
        told_ += "\n";
    }

    // Those that are open though nobody wants them open, once no scene is on and there is no key; and with nothing done by
    // hand, those that are muted and were not.
    std::string End(bool byHand) {
        for (const Do what : {Do::Release, Do::Off, Do::NoKey}) Tell({what});
        std::string wrong;
        for (const wchar_t* id : kMics)
            if (!b.at.mics->Muted(id) && !Wanted(id)) wrong += Narrow(id) + " is open; ";
            else if (!byHand && b.at.mics->Muted(id) && Wanted(id)) wrong += Narrow(id) + " is muted; ";
        return wrong;
    }
    const std::string& Told() const { return told_; }

private:
    bool Wanted(const wchar_t* id) { return wanted_[id] && !blocked_[id]; }
    void Run() {
        b.at.Run(0.5);
        const auto known = std::make_shared<bool>(false);
        b.at.microphone.microphone->WhenKnown([known] { *known = true; });
        b.at.Until([&] { return *known; });
        b.at.Run(0.5);
    }

    Bench b;
    std::map<std::wstring, bool> wanted_;                                                   // by whoever has seen to that one last
    std::map<std::wstring, bool> blocked_{{L"headset", false}, {L"desk", false}, {L"camera", false}};  // muted from here since
    std::string told_;
};

std::string WhatIsWrong(const Story& story, std::string* told = nullptr) {
    Teller teller(story);
    for (const Step& step : story.steps) teller.Tell(step);
    const std::string wrong = teller.End(std::any_of(story.steps.begin(), story.steps.end(), [](const Step& s) { return ByHand(s.what); }));
    if (told) *told = teller.Told();
    return wrong;
}

Story Shortest(Story story) {
    for (bool shorter = true; shorter;) {
        shorter = false;
        for (size_t i = story.steps.size(); i-- > 0;) {
            Story without = story;
            without.steps.erase(without.steps.begin() + static_cast<ptrdiff_t>(i));
            if (WhatIsWrong(without).empty()) continue;
            story = std::move(without);
            shorter = true;
        }
    }
    return story;
}

// MIXBAR_MICROPHONES=1-2000 tells those stories instead.
void TellStories(bool byHand) {
    unsigned first = 1, last = 100;
    char wanted[64] = {};
    size_t length = 0;
    if (getenv_s(&length, wanted, "MIXBAR_MICROPHONES") == 0 && length) sscanf_s(wanted, "%u-%u", &first, &last);
    int wrong = 0;
    for (unsigned seed = first; seed <= last && wrong < 5; ++seed) {
        const Story story = Invent(seed, byHand);
        if (WhatIsWrong(story).empty()) continue;
        ++wrong;
        CHECK(!"each microphone is as somebody wants it");
        const Story least = Shortest(story);
        std::string told;
        const std::string open = WhatIsWrong(least, &told);
        std::printf("    number %u:\n%s    %s\n", seed, told.c_str(), open.c_str());
    }
}

}  // namespace

TEST(NoMicrophoneIsOpenInTheEndThatNobodyWantsOpen) { TellStories(true); }
TEST(MicrophonesNobodyTouchesAreAsBeforeInTheEnd) { TellStories(false); }
