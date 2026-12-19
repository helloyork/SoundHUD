#include "features/microphone.h"

#include <algorithm>

#include "audio/background.h"
#include "core/log.h"
#include "core/tr.h"
#include "core/ui_thread.h"

namespace soundhud {

using audio::MicHold;
using audio::MicOutcome;
using Tone = ui::Notice::Tone;

namespace {

constexpr wchar_t kSection[] = L"microphone";  // in state.json
constexpr wchar_t kMuted[] = L"muted", kBroken[] = L"broken";

// "stage" is missing while nothing is muted; "devices" are those SoundHUD has muted for now and not opened again, "byHand"
// those it has muted for good, "muteAgain" those the key has opened though somebody else had muted them, and "openForScene"
// those a scene has.
constexpr std::pair<const wchar_t*, std::vector<std::wstring> MicHold::*> kLists[] = {
    {L"devices", &MicHold::muted}, {L"muteAgain", &MicHold::lent}, {L"byHand", &MicHold::byHand}, {L"openForScene", &MicHold::borrowed}};
constexpr wchar_t kOwn[] = L"mutedByHand";
constexpr wchar_t kKnown[] = L"known";  // the names of these devices and of those that were there with them, by id

MicHold ReadHold(const json::Value& from) {
    MicHold hold;
    const std::wstring stage = from[L"stage"].AsString();
    hold.stage = stage == kMuted ? MicHold::Stage::Muted : stage == kBroken ? MicHold::Stage::Broken : MicHold::Stage::Open;
    for (const auto& [name, ids] : kLists)
        for (const json::Value& v : from[name].Items())
            if (std::wstring id = v.AsString(); !id.empty()) (hold.*ids).push_back(std::move(id));
    hold.own = hold.stage == MicHold::Stage::Muted && from[kOwn].AsBool();
    for (const auto& [id, name] : from[kKnown].Members()) hold.known.emplace(id, name.AsString());
    return hold;
}

class WindowsSystem : public OutputSystem {
public:
    std::shared_ptr<void> Watch(std::function<void(const audio::OutputList&)> changed) override {
        return std::make_shared<audio::InputWatch>(std::move(changed));
    }
    audio::OutputList List() override { return audio::ListInputs(); }
    audio::SwitchResult MakeDefault(const std::wstring& id, unsigned roles) override { return audio::SetDefaultInput(id, roles); }
    void Run(std::function<void()> work) override { audio::RunInBackground(std::move(work)); }
};

json::Value AsArray(const std::vector<std::wstring>& ids) {
    json::Value all = json::Value::Array();
    for (const std::wstring& id : ids) all.Append(id);
    return all;
}

// The default ones are there, and muted.
bool DefaultsMuted(const std::vector<audio::Mic>& mics) {
    return std::any_of(mics.begin(), mics.end(), [](const audio::Mic& m) { return m.main; }) &&
           std::all_of(mics.begin(), mics.end(), [](const audio::Mic& m) { return !m.main || m.muted; });
}

const wchar_t* NameOf(Microphone::State state) {
    switch (state) {
    case Microphone::State::Unknown: return L"not known";
    case Microphone::State::None: return L"not there";
    case Microphone::State::Open: return L"open";
    case Microphone::State::Muted: return L"muted";
    case Microphone::State::Waiting: return L"muted until the key is held";
    case Microphone::State::Talking: return L"open while the key is held";
    }
    return L"";
}

}  // namespace

std::shared_ptr<OutputSystem> WindowsInputs() { return std::make_shared<WindowsSystem>(); }

// ---------------------------------------------------------------- from the last run to the next

Microphone::Microphone(Services& services, Parts parts)
    : services_(services), talk_(services.keys, std::move(parts.after), [this](bool open) { Talk(open); }) {
    const json::Value& kept = services_.state.Root()[kSection];
    MicHold hold = ReadHold(kept);
    const bool byKey = kept[L"pushToTalk"].AsBool();
    if (hold.stage == MicHold::Stage::Muted && !byKey) hold.lent.clear();  // by hand: then the key has opened nothing
    mute_ = std::make_unique<audio::MicMute>(hold, [this](const MicHold& now) { return Write(now); }, std::move(parts.mics));
    if (!hold.Nothing())
        Log(L"microphone: %zu devices are muted by an earlier run%ls", hold.muted.size(), byKey ? L", for push to talk" : L"");

    std::wstring wrong;
    const uint32_t key = ReadTalkKey(services_.settings, &wrong);
    if (!wrong.empty()) {
        Log(L"microphone: %ls is no key for push to talk", wrong.c_str());
        ui_thread::Post([alive = std::weak_ptr<int>(alive_), this, wrong] {
            if (alive.expired() || closed_) return;
            services_.notices.Show({.title = Tr(Str::HotkeyInvalid, Tr(Str::PushToTalk), wrong), .glyph = kMicGlyph, .tone = Tone::Quiet});
        });
    }
    if (key) {
        talk_.SetKey(key);
        byHand_ = hold.stage == MicHold::Stage::Muted && !byKey;
        Begin();
    } else if (byKey) {
        // It was muted for a key that is gone, and that SoundHUD did not come to its end. Now it is as it was before push to
        // talk, and if that changes whether others hear it, whoever sits there hears of that.
        mute_->GiveBack([this](MicOutcome outcome) {
            if (outcome == MicOutcome::NoMicrophone) return;
            if (outcome != MicOutcome::Done) return SayIfNot(false, outcome, nullptr);
            const bool was = audio::AllMuted(mute_->AsFound()) || DefaultsMuted(mute_->AsFound());
            if (was == Silent()) return;
            if (was) Say(Tr(Str::Unmuted), kMicGlyph, Tone::Plain, nullptr);
            else SayMuted(nullptr);
        });
    }
    Settle();
}

Microphone::~Microphone() { Close(); }

bool Microphone::Write(const MicHold& hold) {
    json::Value& section = services_.state.Section(kSection);
    const json::Value before = section;
    section = json::Value::Object();
    if (hold.stage != MicHold::Stage::Open) section.Set(L"stage", hold.stage == MicHold::Stage::Muted ? kMuted : kBroken);
    for (const auto& [name, ids] : kLists)
        if (!(hold.*ids).empty()) section.Set(name, AsArray(hold.*ids));
    if (hold.own) section.Set(kOwn, true);
    if (!hold.known.empty()) {
        json::Value names = json::Value::Object();
        for (const auto& [id, name] : hold.known) names.Set(id, name);
        section.Set(kKnown, std::move(names));
    }
    // Whose mute it is: this one is taken back when push to talk ends, the other stays.
    if (!hold.Nothing() && talk_.Key() && !byHand_) section.Set(L"pushToTalk", true);
    if (services_.state.Save()) return true;
    Log(L"microphone: state.json cannot be written");
    section = before;  // nothing is muted then, and nothing written later is to say so
    return false;
}

void Microphone::Close() {
    if (closed_) return;
    const bool giveBack = talk_.Key() && !byHand_;
    if (giveBack) {
        ++acting_;
        Log(L"microphone: push to talk ends");
        mute_->GiveBack();
    }
    closed_ = true;
    talk_.SetKey(0);
    watchers_.clear();
    waiting_.clear();
    listening_.reset();
    mute_.reset();
}

// ---------------------------------------------------------------- how it is

Microphone::State Microphone::Now() const {
    if (closed_ || !mute_->Known()) return State::Unknown;
    if (mute_->Mics().empty()) return State::None;
    if (!mute_->Muted()) return mute_->Talking() ? State::Talking : State::Open;
    return talk_.Key() && !byHand_ && mute_->Hold().stage == MicHold::Stage::Muted ? State::Waiting : State::Muted;
}

bool Microphone::Silent() const {
    if (closed_ || !mute_->Known()) return false;
    return mute_->Muted() || DefaultsMuted(mute_->Mics());
}

std::shared_ptr<void> Microphone::Watch(std::function<void()> changed) {
    auto watcher = std::make_shared<std::function<void()>>(std::move(changed));
    if (closed_) return watcher;
    watchers_.push_back(watcher);
    Settle();
    return {watcher.get(), [watcher, alive = std::weak_ptr<int>(alive_), this](void*) mutable {
                watcher.reset();
                if (!alive.expired()) Settle();
            }};
}

void Microphone::WhenKnown(std::function<void()> then) {
    if (closed_) return;
    if (Now() != State::Unknown) return then();
    waiting_.push_back(std::move(then));
    Settle();
}

// Listens for as long as there is a reason to. While SoundHUD's mute is on there is one: somebody may open the microphone.
void Microphone::Settle() {
    if (closed_) return;
    std::erase_if(watchers_, [](const auto& w) { return w.expired(); });
    const bool needed = !watchers_.empty() || !waiting_.empty() || talk_.Key() || mute_->Hold().stage == MicHold::Stage::Muted;
    if (needed == (listening_ != nullptr)) return;
    if (needed) {
        listening_ = mute_->Watch([alive = std::weak_ptr<int>(alive_), this] {
            if (!alive.expired()) Changed();
        });
    } else {
        listening_.reset();
        last_ = State::Unknown;
        stage_ = MicHold::Stage::Open;
    }
}

template <typename F>
void Microphone::Act(F f) {
    const std::weak_ptr<int> alive = alive_;
    ++acting_;
    f();
    if (alive.expired()) return;
    if (--acting_ == 0) Tell();
}

// The devices are known, or somebody has changed something.
void Microphone::Changed() {
    if (acting_ || closed_) return;
    if (Now() == State::Open && stage_ == MicHold::Stage::Muted && (last_ == State::Muted || last_ == State::Waiting)) {
        // Whoever believes it muted has to hear of this.
        Log(L"microphone: somebody else has opened it");
        if (std::exchange(byHand_, false)) Write(mute_->Hold());
        Say(Tr(Str::Unmuted), kMicGlyph, Tone::Plain, nullptr);
    }
    Follow();
    Tell();
}

void Microphone::Tell() {
    if (closed_) return;
    stage_ = mute_->Hold().stage;
    const State now = Now();
    const bool silent = Silent(), news = last_ != now || lastSilent_ != silent;
    if (last_ != now) Log(L"microphone: %ls", NameOf(now));
    last_ = now;
    lastSilent_ = silent;
    if (news) {
        const std::weak_ptr<int> alive = alive_;
        const auto all = watchers_;  // a call may add one, or end one
        for (const auto& weak : all)
            if (const auto watcher = weak.lock()) (*watcher)();
        if (alive.expired() || closed_) return;
    }
    if (Now() != State::Unknown)
        for (const auto& then : std::exchange(waiting_, {})) then();
    Settle();
}

void Microphone::Say(const std::wstring& text, wchar_t glyph, Tone tone, HWND window) {
    services_.notices.Show({.title = Tr(Str::Microphone), .text = text, .glyph = glyph, .tone = tone, .window = window});
}

// ---------------------------------------------------------------- by hand

void Microphone::SetMuted(bool muted, std::function<void(MicOutcome)> done) { Set(muted, true, std::move(done)); }

void Microphone::MuteForNow(std::function<void(MicOutcome)> done) { Set(true, false, std::move(done)); }

void Microphone::BecomesForNow() {
    if (!closed_) mute_->Own(false);
}

void Microphone::Set(bool muted, bool byHand, std::function<void(MicOutcome)> done) {
    if (closed_) return;
    if (Now() == State::Unknown) return WhenKnown([this, muted, byHand, done = std::move(done)] { Set(muted, byHand, done); });
    if (!talk_.Key())
        return Act([&] {
            mute_->Set(muted, [&](MicOutcome outcome) {
                if (byHand) mute_->Own(true);
                if (done) done(outcome);
            });
        });
    byHand_ = muted;
    said_ = false;
    if (mute_->Hold().stage == MicHold::Stage::Muted) {
        // Nothing is to be done to the devices, unless the key is held: what changes is whose mute it is.
        Act([&] {
            mute_->Talk(false);
            if (byHand) mute_->Own(muted);
        });
        Write(mute_->Hold());
        Follow();
        Tell();
        if (done) done(mute_->Mics().empty() ? MicOutcome::NoMicrophone : MicOutcome::Done);
        return;
    }
    Act([&] {
        mute_->Set(true, [&](MicOutcome outcome) {
            if (outcome == MicOutcome::NotKept) byHand_ = false;
            else if (byHand_ && byHand) mute_->Own(true);
            if (done) done(outcome);
        });
    });
    Follow();
}

void Microphone::GiveBack(std::function<void(MicOutcome)> done) {
    if (closed_) return;
    if (Now() == State::Unknown) return WhenKnown([this, done = std::move(done)] { GiveBack(done); });
    if (talk_.Key()) return Set(false, false, std::move(done));  // and waits for the key
    Act([&] { mute_->GiveBack(std::move(done)); });
}

void Microphone::Lend(std::function<void(MicOutcome)> done) {
    if (closed_) return;
    if (Now() == State::Unknown) return WhenKnown([this, done = std::move(done)] { Lend(done); });
    if (talk_.Key()) return SetMuted(false, std::move(done));  // and waits for the key
    Act([&] { mute_->Lend(std::move(done)); });
}

void Microphone::Return() {
    if (!closed_) mute_->Return();
}

void Microphone::GiveBackRest() {
    if (closed_ || talk_.Key() || mute_->Hold().stage != MicHold::Stage::Broken) return;
    Act([&] { mute_->GiveBack(); });
}

void Microphone::Toggle(HWND window) {
    WhenKnown([this, window] {
        const State now = Now();
        if (now == State::None) return SayIfNot(true, MicOutcome::NoMicrophone, window);
        const bool mute = now != State::Muted;
        SetMuted(mute, [this, mute, window](MicOutcome outcome) {
            if (outcome != MicOutcome::Done) return SayIfNot(mute, outcome, window);
            if (mute) SayMuted(window);
            else Say(Tr(talk_.Key() ? Str::PushToTalk : Str::Unmuted), kMicGlyph, Tone::Plain, window);
        });
    });
}

void Microphone::SayMuted(HWND window) { Say(Tr(Str::Muted), kMicOffGlyph, Tone::Off, window); }

void Microphone::SayIfNot(bool muted, MicOutcome outcome, HWND window) {
    if (outcome == MicOutcome::NoMicrophone)
        services_.notices.Show({.title = Tr(Str::NoMicrophone), .glyph = kMicOffGlyph, .tone = Tone::Quiet, .window = window});
    else if (outcome != MicOutcome::Done)
        Say(Tr(muted ? Str::CouldNotMute : Str::CouldNotUnmute), muted ? kMicGlyph : kMicOffGlyph, Tone::Quiet, window);
}

// ---------------------------------------------------------------- push to talk

void Microphone::SetTalkKey(uint32_t key) {
    if (closed_ || key == talk_.Key() || (key && !PushToTalk::CanBe(key))) return;
    WriteTalkKey(services_.settings, key);
    Log(L"microphone: push to talk with %ls", key ? Fmt(L"key 0x%02X", key).c_str() : L"no key");
    const bool was = talk_.Key() != 0;
    // One change for those who watch: in between it would look as if somebody had muted it.
    Act([&] {
        talk_.SetKey(key);  // one that is held ends there
        if (key && !was) {
            byHand_ = mute_->Hold().stage == MicHold::Stage::Muted;
            Begin();
        } else if (!key && !std::exchange(byHand_, false)) {
            mute_->GiveBack([this](MicOutcome outcome) {
                if (outcome != MicOutcome::NoMicrophone) SayIfNot(false, outcome, nullptr);
            });
        }
    });
    Settle();
}

// The microphone is muted from now on, if it is not by hand.
void Microphone::Begin() {
    if (byHand_) return;
    Act([&] {
        mute_->Set(true, [this](MicOutcome outcome) {
            if (outcome != MicOutcome::NoMicrophone) SayIfNot(true, outcome, nullptr);
        });
    });
}

void Microphone::Talk(bool open) {
    if (closed_) return;
    if (byHand_) {
        // Somebody speaks and is not heard. Once is enough: the key may have other uses.
        if (open && !std::exchange(said_, true)) SayMuted(nullptr);
        return;
    }
    if (open) {
        Follow();
    } else if (mute_->Hold().stage == MicHold::Stage::Muted) {
        Act([&] { mute_->Talk(false); });
        // A device that came meanwhile may not have been muted, because that could not be written down.
        if (Now() == State::Open) SayIfNot(true, MicOutcome::NotKept, nullptr);
    } else if (talk_.Key()) {
        Begin();  // somebody else has opened it, or it could not be muted before
    }
}

std::vector<std::wstring> Microphone::Defaults() const {
    std::vector<std::wstring> ids;
    for (const audio::Mic& m : mute_->Mics())
        if (m.main) ids.push_back(m.id);
    return ids;
}

// Opens it while the key is held: when that goes down, when the devices are known only then, and when another device has
// become the default one meanwhile, which is muted. Not when somebody has muted it: that is by hand too.
void Microphone::Follow() {
    if (!talk_.Open() || byHand_ || closed_ || !mute_->Known()) return;
    const std::vector<std::wstring> defaults = Defaults();
    if (mute_->Talking()) {
        if (defaults == defaults_) return;
        const std::vector<audio::Mic>& mics = mute_->Mics();
        if (std::none_of(mics.begin(), mics.end(), [](const audio::Mic& m) { return m.main && m.muted; })) return;
        Log(L"microphone: another device is the default one, and is opened");
        Act([&] {
            mute_->Talk(false);
            mute_->Talk(true);
        });
    } else {
        Act([&] { mute_->Talk(true); });
    }
    defaults_ = defaults;
    // One that was muted before push to talk is not opened unless it is written down that it has to be muted again.
    if (Silent()) SayIfNot(false, MicOutcome::NotKept, nullptr);
}

// ---------------------------------------------------------------- the sectors

namespace {

constexpr wchar_t kMuteSector[] = L"mic.mute";

class MuteMicrophone : public SectorAction {
public:
    // What all the sectors of it hold.
    struct Open {
        MicrophoneParts parts;
        explicit Open(MicrophoneParts p) : parts(std::move(p)) {}
        ~Open() { parts.microphone->Close(); }
    };

    MuteMicrophone(Services& services, std::shared_ptr<Open> open)
        : services_(services), open_(std::move(open)), microphone_(*open_->parts.microphone) {}
    const MicrophoneParts& Parts() const { return open_->parts; }

    wheel::Item Describe(HWND) override {
        if (!watch_) watch_ = microphone_.Watch([this] { services_.sectorsChanged(); });
        wheel::Item item{.label = Tr(Str::WheelMuteMicrophone), .glyph = kMicOffGlyph};
        switch (microphone_.Now()) {
        case Microphone::State::None: item.detail = Tr(Str::WheelNoMicrophone); break;
        case Microphone::State::Muted:
            item.label = Tr(Str::WheelUnmuteMicrophone);
            item.on = true;
            break;
        case Microphone::State::Waiting:
        case Microphone::State::Talking: item.detail = Tr(Str::PushToTalk); break;
        case Microphone::State::Open:
        case Microphone::State::Unknown: break;
        }
        return item;
    }
    void Dismiss() override { watch_.reset(); }
    void Run(HWND foreground) override {
        microphone_.Toggle(foreground);
        Dismiss();
    }

private:
    Services& services_;
    const std::shared_ptr<Open> open_;
    Microphone& microphone_;
    std::shared_ptr<void> watch_;
};

}  // namespace

MicrophoneParts RegisterMicrophone(Services& services, Actions& actions, Microphone::Parts parts, std::shared_ptr<OutputSystem> inputs) {
    const MicrophoneParts all{std::make_shared<Microphone>(services, std::move(parts)), std::make_shared<Inputs>(services, std::move(inputs))};
    actions.Add(kMuteSector, std::make_unique<MuteMicrophone>(services, std::make_shared<MuteMicrophone::Open>(all)));
    actions.Add(L"input", MakeSwitchSector(services, all.inputs));
    return all;
}

MicrophoneParts RegisterMicrophone(Services& services, Actions& actions) {
    return RegisterMicrophone(services, actions, {audio::WindowsMics(), WindowsAfter()}, WindowsInputs());
}

MicrophoneParts MicrophoneOf(const Actions& actions) {
    const auto* sector = dynamic_cast<const MuteMicrophone*>(actions.Find(kMuteSector));
    return sector ? sector->Parts() : MicrophoneParts{};
}

}  // namespace soundhud
