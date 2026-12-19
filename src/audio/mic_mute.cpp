#include "audio/mic_mute.h"

#include <mmdeviceapi.h>
#include <wrl/implements.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <utility>

#include "audio/background.h"
#include "audio/devices.h"
#include "core/log.h"
#include "core/reach.h"
#include "core/ui_thread.h"

namespace soundhud::audio {

using Microsoft::WRL::ComPtr;

namespace {

using Ids = std::vector<std::wstring>;

bool In(const Ids& ids, const std::wstring& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }

void Add(Ids& ids, const std::wstring& id) {
    if (!In(ids, id)) ids.push_back(id);
}

}  // namespace

// ---------------------------------------------------------------- what is decided

bool AllMuted(const std::vector<Mic>& mics) {
    return !mics.empty() && std::all_of(mics.begin(), mics.end(), [](const Mic& m) { return m.muted; });
}

MicPlan PlanMute(const std::vector<Mic>& mics, const MicHold& hold) {
    MicPlan plan;
    plan.hold = hold;
    plan.hold.stage = MicHold::Stage::Muted;
    const bool begins = hold.stage != MicHold::Stage::Muted;
    if (begins) plan.hold.own = false;
    for (const Mic& m : mics) {
        if (m.muted) continue;
        plan.mute.push_back(m.id);
        if (begins) std::erase(plan.hold.byHand, m.id);  // an earlier mute, and it has been opened since
        if (!In(hold.lent, m.id) && !In(plan.hold.byHand, m.id)) Add(plan.hold.own ? plan.hold.byHand : plan.hold.muted, m.id);
    }
    return plan;
}

MicPlan PlanOpen(const std::vector<Mic>& mics, const MicHold& hold, bool defaults) {
    MicPlan plan;
    plan.hold = hold;
    plan.hold.stage = MicHold::Stage::Open;
    plan.hold.own = false;
    if (defaults)
        for (const std::wstring& id : std::exchange(plan.hold.byHand, {})) Add(plan.hold.muted, id);
    for (const Mic& m : mics) {
        if (m.muted && ((defaults && m.main) || In(plan.hold.muted, m.id))) plan.open.push_back(m.id);
        if (!In(hold.lent, m.id)) continue;
        if (defaults) std::erase(plan.hold.lent, m.id);  // whoever opens them by hand wants them open
        else if (!m.muted) plan.mute.push_back(m.id);
    }
    return plan;
}

MicPlan PlanChange(const Ids& before, const std::vector<Mic>& mics, const MicHold& hold) {
    MicPlan plan;
    plan.hold = hold;
    switch (hold.stage) {
    case MicHold::Stage::Open:
        return PlanOpen(mics, hold, false);
    case MicHold::Stage::Muted:
        // One that was there and is open now has been opened by somebody. One that was not has only just been plugged in.
        if (std::any_of(mics.begin(), mics.end(), [&](const Mic& m) { return !m.muted && In(before, m.id); })) {
            plan.hold = AfterOpening(mics, hold);
            plan.hold.stage = MicHold::Stage::Broken;
            plan.hold.own = false;
            for (const Mic& m : mics)
                if (!m.muted && In(before, m.id)) std::erase(plan.hold.lent, m.id);
            return plan;
        }
        return PlanMute(mics, hold);
    case MicHold::Stage::Broken:
        plan.hold = AfterOpening(mics, hold);
        return plan;
    }
    return plan;
}

MicHold AfterOpening(const std::vector<Mic>& mics, MicHold hold) {
    for (Ids* ids : {&hold.muted, &hold.byHand})
        std::erase_if(*ids, [&](const std::wstring& id) {
            return std::any_of(mics.begin(), mics.end(), [&](const Mic& m) { return m.id == id && !m.muted; });
        });
    if (hold.stage != MicHold::Stage::Muted)
        std::erase_if(hold.lent, [&](const std::wstring& id) {
            return std::any_of(mics.begin(), mics.end(), [&](const Mic& m) { return m.id == id && m.muted; });
        });
    if (hold.stage == MicHold::Stage::Broken && hold.muted.empty()) hold.stage = MicHold::Stage::Open;
    return hold;
}

MicHold Recognise(const std::map<std::wstring, std::wstring>& there, MicHold hold) {
    // Whether SoundHUD may open what is in there.
    const std::pair<Ids*, bool> lists[] = {{&hold.muted, true}, {&hold.byHand, true}, {&hold.lent, false}, {&hold.borrowed, false}};
    struct Kind {
        Ids gone, come;
    };
    std::map<std::wstring, Kind> kinds;
    for (const auto& [id, name] : hold.known)
        if (!name.empty() && !there.contains(id)) kinds[name].gone.push_back(id);
    for (const auto& [id, name] : there)
        if (!name.empty() && !hold.known.contains(id) && std::ranges::none_of(lists, [&](const auto& l) { return In(*l.first, id); }))
            kinds[name].come.push_back(id);
    // Where SoundHUD did not look out, others may have come and been muted while it ran.
    const bool lookedOut = hold.LooksOut();
    for (const auto& [name, kind] : kinds) {
        const auto& [gone, come] = kind;
        if (gone.empty() || come.empty()) continue;
        bool found = false;
        for (const auto& [list, opens] : lists) {
            const auto on = static_cast<size_t>(std::ranges::count_if(gone, [&](const std::wstring& id) { return In(*list, id); }));
            if (!on || (opens && (!lookedOut || on != gone.size() || come.size() > gone.size()))) continue;
            for (const std::wstring& id : come) Add(*list, id);
            found = true;
        }
        Log(L"microphones: %ls has gone and %ls", name.c_str(), found ? L"is there under another id" : L"may be there under another id, which is left alone");
        if (found)
            for (const std::wstring& id : gone) hold.known[id].clear();
    }
    return hold;
}

// ---------------------------------------------------------------- Windows

namespace {

class MuteCallback : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                                         IAudioEndpointVolumeCallback> {
public:
    MuteCallback(const GUID& own, std::function<void()> changed) : own_(own), changed_(std::move(changed)) {}
    STDMETHODIMP OnNotify(AUDIO_VOLUME_NOTIFICATION_DATA* data) override {
        if (!data || data->guidEventContext == own_) return last_ = -1, S_OK;
        // Programs for calls turn the level up and down all the time. That is not what we are here for.
        const int now = data->bMuted != FALSE;
        if (last_.exchange(now) != now) changed_();
        return S_OK;
    }

private:
    const GUID own_;
    std::atomic<int> last_ = -1;  // what the last notification said; -1: there was none, or we have changed it since
    const std::function<void()> changed_;
};

constexpr int kTimes = 10;
constexpr DWORD kAgainMs = 100;

class CoreAudioMics : public MicSystem {
public:
    std::vector<MicEndpoint> Find() override {
        std::vector<MicEndpoint> all;
        for (const InputDevice& d : ListInputs()) {
            ComPtr<IMMDevice> device;
            MicEndpoint m{d.id, (d.roles & (kConsole | kCommunications)) != 0, nullptr, InputName(d, {d})};
            std::wstring found;
            // A device that has just been plugged in may refuse at first, and is the one that matters here.
            for (int i = 0; i < kTimes && SUCCEEDED(FindInput(d.id, eConsole, &device, &found)); ++i) {
                if (i) Sleep(kAgainMs);
                if (SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                                               reinterpret_cast<void**>(m.volume.ReleaseAndGetAddressOf()))))
                    break;
            }
            if (m.volume) all.push_back(std::move(m));
            else Log(L"microphones: %ls does not open, so it cannot be muted", d.id.c_str());
        }
        return all;
    }
    std::shared_ptr<void> Listen(std::function<void()> changed) override {
        return DeviceEvents::Register([changed = std::move(changed)](DeviceEvents::What) { changed(); }, eCapture);
    }
};

constexpr GUID kContext = {0x51c7e0d4, 0x28ba, 0x47f3, {0x9d, 0x0c, 0x66, 0xe1, 0x3f, 0x92, 0xb5, 0x08}};  // marks our own changes

}  // namespace

std::shared_ptr<MicSystem> WindowsMics() { return std::make_shared<CoreAudioMics>(); }

// ---------------------------------------------------------------- the microphones of the moment

namespace {

// What is registered with Windows, for as long as somebody has to know. Shared with the work it has in the background.
struct Ear : std::enable_shared_from_this<Ear> {
    std::shared_ptr<MicSystem> system;
    // UI thread; both are empty once nobody wants to know any more.
    std::function<void(std::vector<MicEndpoint>)> found;
    std::function<void()> changed;

    // Background, one after the other; the UI thread never takes the lock.
    std::mutex looking;
    std::shared_ptr<void> devices;
    std::vector<std::pair<ComPtr<IAudioEndpointVolume>, ComPtr<IAudioEndpointVolumeCallback>>> mutes;
    std::atomic<bool> ended = false, queued = false, telling = false;

    void Look() {
        if (queued.exchange(true)) return;
        RunInBackground([self = shared_from_this()] {
            std::lock_guard<std::mutex> hold(self->looking);
            self->queued = false;
            if (self->ended) return;
            // Listen first and look afterwards, so that no change falls in between.
            if (!self->devices)
                self->devices = self->system->Listen([weak = self->weak_from_this()] {
                    if (const auto ear = weak.lock()) ear->Look();
                });
            self->LetGo();
            std::vector<MicEndpoint> all = self->system->Find();
            for (const MicEndpoint& m : all) {
                auto callback = Microsoft::WRL::Make<MuteCallback>(kContext, [weak = self->weak_from_this()] {
                    if (const auto ear = weak.lock()) ear->Tell();
                });
                if (callback && SUCCEEDED(m.volume->RegisterControlChangeNotify(callback.Get()))) self->mutes.emplace_back(m.volume, callback);
            }
            ui_thread::Post([self, all = std::move(all)]() mutable {
                if (self->found) std::function(self->found)(std::move(all));
            });
        });
    }
    void Tell() {
        if (telling.exchange(true)) return;
        ui_thread::Post([self = shared_from_this()] {
            self->telling = false;
            if (self->changed) std::function(self->changed)();
        });
    }
    void LetGo() {
        for (const auto& [volume, callback] : mutes) volume->UnregisterControlChangeNotify(callback.Get());
        mutes.clear();
    }
    void End() {
        found = nullptr;
        changed = nullptr;
        ended = true;
        RunInBackground([self = shared_from_this()] {
            std::lock_guard<std::mutex> hold(self->looking);
            self->LetGo();
            self->devices.reset();
        });
    }
};

}  // namespace

struct MicMute::State : std::enable_shared_from_this<State> {
    struct Order {
        enum class What { Mute, Open, Lend, GiveBack } what;
        std::function<void(MicOutcome)> done;
    };

    std::shared_ptr<MicSystem> system;
    Keep keep;
    MicHold hold;
    std::vector<std::weak_ptr<std::function<void()>>> watchers;

    std::shared_ptr<Ear> ear;  // while it has to be known how things are
    bool known = false;
    std::vector<MicEndpoint> endpoints;
    std::vector<Mic> mics;      // as they were when last looked at
    std::vector<Mic> asFound;   // and when looked at for the first time
    std::vector<Order> orders;  // that wait for the devices to be found
    bool recognised = false;    // the devices have been looked at since SoundHUD has started
    bool gone = false;          // the MicMute has been destroyed, perhaps by one of the calls below
    bool talking = false;

    // Begins or stops to listen, as needed.
    void Settle() {
        if (gone) return;
        std::erase_if(watchers, [](const auto& w) { return w.expired(); });
        const bool needed = !watchers.empty() || !orders.empty() || talking || hold.LooksOut();
        if (needed == (ear != nullptr)) return;
        if (!needed) {
            ear->End();
            ear.reset();
            known = false;
            endpoints.clear();
            mics.clear();
            return;
        }
        ear = std::make_shared<Ear>();
        ear->system = system;
        ear->found = [weak = weak_from_this()](std::vector<MicEndpoint> all) {
            if (const auto self = weak.lock()) self->Found(std::move(all));
        };
        ear->changed = [weak = weak_from_this()] {
            if (const auto self = weak.lock(); self && self->known) self->Changed();
        };
        ear->Look();
    }

    Ids ThereNow() const {
        Ids ids;
        for (const Mic& m : mics) ids.push_back(m.id);
        return ids;
    }

    void Read() {
        mics.clear();
        for (const MicEndpoint& e : endpoints) {
            BOOL muted = FALSE;
            if (SUCCEEDED(e.volume->GetMute(&muted))) mics.push_back({e.id, e.main, muted != FALSE});  // else it has just gone
        }
    }

    HRESULT Carry(const Ids& ids, bool muted) {
        HRESULT result = S_OK;
        for (const MicEndpoint& e : endpoints) {
            if (!In(ids, e.id)) continue;
            const HRESULT hr = MayChangeMicrophone(e.id, L"the mute") ? e.volume->SetMute(muted, &kContext) : E_ACCESSDENIED;
            if (FAILED(hr)) {
                Log(L"microphones: could not %ls %ls (0x%08X)", muted ? L"mute" : L"open", e.id.c_str(), static_cast<unsigned>(hr));
                result = hr;
            }
        }
        return result;
    }

    // With the devices that are there.
    MicHold Complete(MicHold now) const {
        if (now.Nothing()) now.known.clear();
        else
            for (const MicEndpoint& e : endpoints)
                if (!e.name.empty()) now.known[e.id] = e.name;
        return now;
    }

    // False if it could not be kept; then it is as it was.
    bool Remember(const MicHold& what) {
        const MicHold now = Complete(what);
        if (now == hold) return true;
        if (keep && !keep(now)) return false;
        hold = now;
        return true;
    }

    // To have less to undo needs nobody's permission.
    void Forget(const MicHold& now) {
        if (!Remember(now)) hold = Complete(now);
    }

    bool Do(const MicPlan& plan) {
        // Muting one that was lent leaves less to undo, so it need not be kept first.
        if (!plan.mute.empty() && plan.hold.stage == MicHold::Stage::Muted && !Remember(plan.hold)) return false;
        Carry(plan.mute, true);
        Carry(plan.open, false);
        if (!plan.mute.empty() || !plan.open.empty()) {
            Read();
            Log(L"microphones: %zu muted, %zu opened; %ls", plan.mute.size(), plan.open.size(), AllMuted(mics) ? L"all of them are muted" : L"not all are muted");
        }
        // What is as it was is struck off only now: should SoundHUD end in between, the next one sees to the rest.
        Forget(plan.hold.stage == MicHold::Stage::Muted ? plan.hold : AfterOpening(mics, plan.hold));
        return true;
    }

    void Found(std::vector<MicEndpoint> all) {
        const std::shared_ptr<State> alive = shared_from_this();
        const std::vector<Mic> last = mics;
        const MicHold held = hold;
        const bool first = !known;
        Ids before = ThereNow();
        endpoints = std::move(all);
        known = true;
        Read();
        // Only now: a device that comes later on is a new one. What has been found is kept before anything is opened because of
        // it, and if that cannot be, nothing has been found.
        if (!std::exchange(recognised, true)) {
            std::map<std::wstring, std::wstring> there;
            for (const MicEndpoint& e : endpoints) there.emplace(e.id, e.name);
            Remember(Recognise(there, hold));
        }
        // Whether what is open was opened while SoundHUD was not looking, or has been plugged in meanwhile, nobody can tell.
        // Nothing is muted that nobody asked for just now. If somebody did, that decides about all of them, and what was kept
        // is not forgotten first: the one before may have been killed while the key of push to talk was held.
        if (first) {
            asFound = mics;
            before = ThereNow();
        }
        if (!first || orders.empty()) Follow(before);
        for (Order& o : std::exchange(orders, {}))
            if (!gone) Carry(o);
        if (first || mics != last || hold != held) Tell();
        Settle();
    }

    // Somebody else has changed a mute.
    void Changed() {
        const std::shared_ptr<State> alive = shared_from_this();
        const std::vector<Mic> last = mics;
        const MicHold held = hold;
        Read();
        // One that somebody opens by itself is not borrowed any more; and one that somebody mutes while the key has it open is
        // not SoundHUD's to open again.
        MicHold now = hold;
        for (const Mic& m : mics) {
            const auto was = std::find_if(last.begin(), last.end(), [&](const Mic& l) { return l.id == m.id; });
            if (was == last.end() || was->muted == m.muted) continue;
            if (!m.muted) {
                std::erase(now.borrowed, m.id);
                continue;
            }
            // Nor is an id that has been found under another one: should this be that device, it may have the old one again.
            for (Ids* ids : {&now.muted, &now.byHand})
                std::erase_if(*ids, [&](const std::wstring& id) {
                    const auto was = now.known.find(id);
                    return id == m.id || (was != now.known.end() && was->second.empty());
                });
        }
        Forget(now);
        Follow(ThereNow());
        if (mics != last || hold != held) Tell();
        Settle();
    }

    void Follow(const Ids& before) {
        if (talking) return;  // what is open now is open because of us; the rest is seen to when it is muted again
        const MicHold::Stage stage = hold.stage;
        Do(PlanChange(before, mics, hold));
        if (stage != hold.stage && stage == MicHold::Stage::Muted) Log(L"microphones: somebody else has opened one, so the mute is over");
    }

    void Carry(Order& order) {
        const std::function<void(MicOutcome)> done = std::move(order.done);
        const MicOutcome outcome = Obey(order.what);
        if (done) done(outcome);
    }

    // Letting go of the key closes what it has opened, also when a new device could not be added to what is kept: those
    // were muted before, so there is nothing new to undo.
    void StopTalking() {
        if (!std::exchange(talking, false)) return;
        Ids opened = hold.muted;
        for (const Ids* ids : {&hold.lent, &hold.byHand})
            for (const std::wstring& id : *ids) Add(opened, id);
        Carry(opened, true);
        Read();
    }

    MicOutcome Obey(Order::What what) {
        bool refused = false;
        if (what == Order::What::Mute) {
            // What the key has open was not opened by somebody, so whose it is stays the same.
            MicHold from = hold;
            if (talking) from.stage = MicHold::Stage::Muted;
            if (!Do(PlanMute(mics, from))) {
                StopTalking();
                return MicOutcome::NotKept;
            }
            refused = !mics.empty() && !AllMuted(mics);
        } else {
            MicPlan plan = PlanOpen(mics, hold, what != Order::What::GiveBack);
            if (what == Order::What::Lend) {
                MicHold now = hold;
                for (const std::wstring& id : plan.open)
                    if (!In(plan.hold.muted, id)) Add(now.borrowed, id);
                Forget(now);  // before they are opened, and it is not worth refusing the scene if it cannot be written down
                plan.hold.borrowed = now.borrowed;
            } else if (what == Order::What::Open) {
                for (const Mic& m : mics)
                    if (m.main) std::erase(plan.hold.borrowed, m.id);  // whoever opens them by hand wants them open
            }
            Do(plan);
            refused = std::any_of(mics.begin(), mics.end(), [&](const Mic& m) { return In(m.muted ? plan.open : plan.mute, m.id); });
        }
        talking = false;
        return mics.empty() ? MicOutcome::NoMicrophone : refused ? MicOutcome::Refused : MicOutcome::Done;
    }

    void Give(Order order) {
        const std::shared_ptr<State> alive = shared_from_this();
        if (!known) {
            orders.push_back(std::move(order));
            Settle();
            return;
        }
        Carry(order);
        Tell();
        Settle();
    }

    void Talk(bool open) {
        if (!known || open == talking || (open && hold.stage == MicHold::Stage::Open)) return;
        const std::shared_ptr<State> alive = shared_from_this();
        if (open) {
            Ids ids = PlanOpen(mics, hold, true).open;
            MicHold now = hold;
            const auto ours = [&](const std::wstring& id) { return In(hold.muted, id) || In(hold.byHand, id); };
            for (const std::wstring& id : ids)
                if (!ours(id)) Add(now.lent, id);
            if (!Remember(now)) std::erase_if(ids, [&](const std::wstring& id) { return !ours(id) && !In(hold.lent, id); });
            talking = true;
            Carry(ids, false);
            Read();
        } else {
            Obey(Order::What::Mute);
        }
        Tell();
        Settle();
    }

    void Own(bool byHand) {
        if (hold.stage != MicHold::Stage::Muted) return;
        MicHold now = hold;
        now.own = byHand;
        for (const std::wstring& id : std::exchange(byHand ? now.muted : now.byHand, {})) Add(byHand ? now.byHand : now.muted, id);
        Forget(now);
    }

    void Return() {
        MicHold now = hold;
        for (const std::wstring& id : std::exchange(now.borrowed, {})) {
            std::erase(now.muted, id);
            std::erase(now.byHand, id);
        }
        if (now.stage == MicHold::Stage::Broken && now.muted.empty()) now.stage = MicHold::Stage::Open;
        Forget(now);
        Settle();
    }

    void Tell() {
        const auto all = watchers;
        for (const auto& weak : all)
            if (const auto changed = weak.lock(); changed && !gone) (*changed)();
    }
};

MicMute::MicMute(MicHold kept, Keep keep, std::shared_ptr<MicSystem> system) : state_(std::make_shared<State>()) {
    state_->hold = std::move(kept);
    state_->keep = std::move(keep);
    state_->system = std::move(system);
    state_->Settle();
}

MicMute::~MicMute() {
    state_->gone = true;
    state_->watchers.clear();
    if (state_->ear) state_->ear->End();
    state_->ear.reset();
}

std::shared_ptr<void> MicMute::Watch(std::function<void()> changed) {
    struct Watcher {
        std::weak_ptr<State> state;
        std::shared_ptr<std::function<void()>> call;
        ~Watcher() {
            call.reset();
            if (const auto s = state.lock()) s->Settle();
        }
    };
    auto watcher = std::make_shared<Watcher>();
    watcher->state = state_;
    watcher->call = std::make_shared<std::function<void()>>(std::move(changed));
    state_->watchers.push_back(watcher->call);
    if (state_->known)
        ui_thread::Post([weak = std::weak_ptr(watcher->call)] {
            if (const auto call = weak.lock()) (*call)();
        });
    state_->Settle();
    return watcher;
}

bool MicMute::Known() const { return state_->known; }
const std::vector<Mic>& MicMute::Mics() const { return state_->mics; }
bool MicMute::Talking() const { return state_->talking; }
const MicHold& MicMute::Hold() const { return state_->hold; }
const std::vector<Mic>& MicMute::AsFound() const { return state_->asFound; }
void MicMute::Set(bool muted, std::function<void(MicOutcome)> done) {
    state_->Give({muted ? State::Order::What::Mute : State::Order::What::Open, std::move(done)});
}
void MicMute::GiveBack(std::function<void(MicOutcome)> done) { state_->Give({State::Order::What::GiveBack, std::move(done)}); }
void MicMute::Lend(std::function<void(MicOutcome)> done) { state_->Give({State::Order::What::Lend, std::move(done)}); }
void MicMute::Own(bool byHand) { state_->Own(byHand); }
void MicMute::Return() { state_->Return(); }
void MicMute::Talk(bool open) { state_->Talk(open); }

}  // namespace soundhud::audio
