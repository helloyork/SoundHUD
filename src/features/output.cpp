#include "features/output.h"

#include <algorithm>

#include "audio/background.h"
#include "core/log.h"
#include "core/ui_thread.h"

namespace soundhud {

using audio::OutputDevice;
using audio::OutputList;

namespace {

const OutputDevice* Find(const OutputList& list, const std::wstring& id) {
    for (const OutputDevice& d : list)
        if (d.id == id) return &d;
    return nullptr;
}

const OutputDevice* Current(const OutputList& list) {
    for (const OutputDevice& d : list)
        if (d.IsDefault()) return &d;
    return nullptr;
}

// The device `steps` places after `from` in the list (before it, when negative), around the ends. `from`
// need not be in the list any more: then the places are counted from where it would be. Null is a place
// before the first.
const OutputDevice& Move(const OutputList& list, const OutputDevice* from, int steps) {
    const int count = static_cast<int>(list.size());
    const auto at = from ? std::lower_bound(list.begin(), list.end(), *from, audio::ComesBefore) : list.begin();
    const bool there = from && at != list.end() && at->id == from->id;
    const int place = static_cast<int>(at - list.begin()) + steps - (!there && steps > 0 ? 1 : 0);
    return list[((place % count) + count) % count];
}

}  // namespace

bool OutputChoice::Skipped(const std::wstring& id) const {
    return std::find(skip_.begin(), skip_.end(), id) != skip_.end();
}

OutputList OutputChoice::Rotation() const {
    OutputList list;
    for (const OutputDevice& d : devices_)
        if (d.IsDefault() || !Skipped(d.id)) list.push_back(d);
    return list;
}

void OutputChoice::SetDevices(OutputList devices) {
    devices_ = std::move(devices);
    known_ = true;
    if (pick_) {
        // Keep up with a new name or a change of default, but hold on to a pick that has gone.
        if (const OutputDevice* d = Find(devices_, pick_->id)) pick_ = *d;
    }
    if (const int steps = std::exchange(waiting_, 0)) Scroll(steps);
}

void OutputChoice::Scroll(int steps) {
    if (!steps) return;
    scrolled_ = true;
    if (!known_) {
        waiting_ += steps;
        return;
    }
    const OutputList list = Rotation();
    if (list.empty() || (list.size() == 1 && !pick_ && list[0].IsDefault())) return;  // nowhere to go
    const OutputDevice* from = pick_ ? &*pick_ : Current(list);
    pick_ = OutputDevice(Move(list, from, -steps));
}

void OutputChoice::Pick(OutputDevice device) {
    scrolled_ = true;
    waiting_ = 0;
    pick_ = std::move(device);
}

bool OutputChoice::Center(wheel::Center* center) const {
    if (!scrolled_) return false;
    *center = {};
    if (!known_) return true;
    const OutputList list = Rotation();
    if (!pick_) {
        *center = {L"—", Tr(devices_.empty() ? words_->noneShort : Str::NoOtherDevices)};
        return true;
    }
    const OutputDevice* d = Find(devices_, pick_->id);
    if (!d) {
        *center = {L"—", Tr(Str::DeviceDisconnected)};
        return true;
    }
    const auto place = std::find_if(list.begin(), list.end(), [&](const OutputDevice& o) { return o.id == d->id; });
    // A skipped device can only be picked while it is the default. If it stops being that, it has no place.
    if (place != list.end()) center->value = Fmt(L"%d/%d", static_cast<int>(place - list.begin()) + 1, static_cast<int>(list.size()));
    center->caption = audio::OutputName(*d, devices_);
    return true;
}

OutputChoice::Decision OutputChoice::Release() const {
    using Kind = Decision::Kind;
    if (pick_) {
        const OutputDevice* d = Find(devices_, pick_->id);
        if (!d) return {Kind::Gone, *pick_};
        return {d->roles == audio::kAllRoles ? Kind::Already : Kind::Switch, *d};
    }
    if (devices_.empty()) return {Kind::NoDevices, {}};
    const OutputList list = Rotation();
    const OutputDevice* current = Current(list);
    if (list.empty()) return {Kind::AllSkipped, devices_.front()};
    if (current && list.size() == 1) return {devices_.size() == 1 ? Kind::OnlyOne : Kind::AllSkipped, *current};
    return {Kind::Switch, Move(list, current, 1)};
}

ui::Notice OutputNotice(const OutputChoice::Decision& decision, const audio::SwitchResult& result, const OutputList& all,
                        const DeviceWords& words) {
    using Kind = OutputChoice::Decision::Kind;
    ui::Notice n;
    n.title = OutputName(decision.device, all);
    n.glyph = audio::Glyph(decision.device.form);
    n.tone = ui::Notice::Tone::Quiet;
    switch (decision.kind) {
    case Kind::Switch:
        if (result.Ok()) {
            n.tone = ui::Notice::Tone::Plain;  // the device it is now is all there is to say
        } else if ((result.roles & (audio::kConsole | audio::kMultimedia)) == (audio::kConsole | audio::kMultimedia)) {
            n.text = Tr(Str::NotSwitchedForCommunications);
            n.tone = ui::Notice::Tone::Plain;
        } else {
            n.text = Tr(Str::CouldNotSwitch);
        }
        break;
    case Kind::NoDevices:
        n.title = Tr(words.none);
        n.glyph = words.glyph;
        break;
    case Kind::OnlyOne: n.text = Tr(Str::NoOtherDevices); break;
    case Kind::AllSkipped: n.text = Tr(Str::OtherDevicesExcluded); break;
    case Kind::Already: n.text = Tr(Str::CurrentDevice); break;
    case Kind::Gone: n.text = Tr(Str::Disconnected); break;
    }
    return n;
}

// ---- The devices, shared

namespace {

class WindowsSystem : public OutputSystem {
public:
    std::shared_ptr<void> Watch(std::function<void(const OutputList&)> changed) override {
        return std::make_shared<audio::OutputWatch>(std::move(changed));
    }
    OutputList List() override { return audio::ListOutputs(); }
    audio::SwitchResult MakeDefault(const std::wstring& id, unsigned roles) override { return audio::SetDefaultOutput(id, roles); }
    void Run(std::function<void()> work) override { audio::RunInBackground(std::move(work)); }
};

}  // namespace

std::shared_ptr<OutputSystem> WindowsOutputs() {
    return std::make_shared<WindowsSystem>();
}

void Outputs::Switch(OutputChoice choice, HWND window, std::function<void(unsigned roles)> done) {
    system_->Run([choice = std::move(choice), window, done = std::move(done), system = system_, turn = turn_,
                  words = &words_, notices = &services_.notices]() mutable {
        std::lock_guard<std::mutex> hold(*turn);
        const OutputList all = system->List();
        choice.SetDevices(all);
        const OutputChoice::Decision decision = choice.Release();
        audio::SwitchResult result;
        if (decision.kind == OutputChoice::Decision::Kind::Already) result.roles = decision.device.roles;
        if (decision.kind == OutputChoice::Decision::Kind::Switch) {
            result = system->MakeDefault(decision.device.id);
            Log(L"%ls: switching to %ls %ls: default for roles %u, 0x%08X", words->section,
                audio::FullName(decision.device).c_str(), decision.device.id.c_str(), result.roles, static_cast<unsigned>(result.error));
        }
        ui::Notice notice = OutputNotice(decision, result, all, *words);
        notice.window = window;
        ui_thread::Post([notices, notice = std::move(notice), done = std::move(done), roles = result.roles] {
            notices->Show(notice);
            if (done) done(roles);
        });
    });
}

void Outputs::Look(std::function<void(const OutputList&)> done) {
    system_->Run([done = std::move(done), system = system_, turn = turn_] {
        std::lock_guard<std::mutex> hold(*turn);
        ui_thread::Post([done, all = system->List()] { done(all); });
    });
}

void Outputs::Set(const std::wstring& device, const std::wstring& calls, std::function<void(const OutputList&)> done) {
    system_->Run([device, calls, done = std::move(done), system = system_, turn = turn_, words = &words_] {
        constexpr unsigned kMain = audio::kConsole | audio::kMultimedia;
        std::lock_guard<std::mutex> hold(*turn);
        const OutputList before = system->List();
        const auto make = [&](const std::wstring& id, unsigned roles) {
            const OutputDevice* d = Find(before, id);
            if (!d || (d->roles & roles) == roles) return;
            const audio::SwitchResult result = system->MakeDefault(id, roles);
            Log(L"%ls: %ls %ls is to be the default for roles %u: now for %u, 0x%08X", words->section, audio::FullName(*d).c_str(), id.c_str(),
                roles, result.roles, static_cast<unsigned>(result.error));
        };
        if (device == calls) {
            make(device, audio::kAllRoles);
        } else {
            make(device, kMain);
            make(calls, audio::kCommunications);
        }
        ui_thread::Post([done, all = system->List()] { done(all); });
    });
}

std::vector<std::wstring> Outputs::Skipped() const {
    std::vector<std::wstring> ids;
    for (const json::Value& v : services_.settings.Root()[words_.section][L"skip"].Items())
        if (std::wstring id = v.AsString(); !id.empty()) ids.push_back(std::move(id));
    return ids;
}

bool Outputs::IsSkipped(const std::wstring& id) const {
    const std::vector<std::wstring> ids = Skipped();
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

void Outputs::SetSkipped(const std::wstring& id, bool skipped) {
    if (id.empty() || IsSkipped(id) == skipped) return;
    // The others stay as they are, also those that are not plugged in at the moment.
    json::Value list = json::Value::Array();
    for (const std::wstring& other : Skipped())
        if (other != id) list.Append(other);
    if (skipped) list.Append(id);
    services_.settings.Section(words_.section).Set(L"skip", std::move(list));
    services_.settings.SaveSoon();
}

// ---- The sector

namespace {

class SwitchOutput : public SectorAction {
public:
    SwitchOutput(Services& services, std::shared_ptr<Outputs> outputs)
        : services_(services), outputs_(std::move(outputs)) {}

    wheel::Item Describe(HWND) override { return {Tr(outputs_->Words().sector), outputs_->Words().glyph}; }

    // The devices are only looked up once there is scrolling, and then followed until the sector is left.
    // The first notch does not wait for them: the candidate appears when they are there.
    bool Scroll(int steps, wheel::Center* center) override {
        if (steps && !watch_) {
            choice_ = outputs_->Choice();
            watch_ = outputs_->Watch([this](const OutputList& devices) {
                choice_.SetDevices(devices);
                services_.sectorsChanged();
            });
        }
        choice_.Scroll(steps);
        return choice_.Center(center);
    }

    void Dismiss() override {
        watch_.reset();
        choice_ = OutputChoice();
    }

    void Run(HWND foreground) override {
        OutputChoice choice = watch_ ? choice_ : outputs_->Choice();
        Dismiss();
        outputs_->Switch(std::move(choice), foreground);
    }

private:
    Services& services_;
    const std::shared_ptr<Outputs> outputs_;
    OutputChoice choice_;
    std::shared_ptr<void> watch_;
};

}  // namespace

std::unique_ptr<SectorAction> MakeSwitchSector(Services& services, std::shared_ptr<Outputs> devices) {
    return std::make_unique<SwitchOutput>(services, std::move(devices));
}

void RegisterOutput(Services& services, Actions& actions, std::shared_ptr<Outputs> outputs) {
    actions.Add(L"output", MakeSwitchSector(services, std::move(outputs)));
}

}  // namespace soundhud
