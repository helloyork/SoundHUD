#include "features/panels/app_devices.h"

#include <algorithm>

#include "core/tr.h"

namespace soundhud {

namespace {

constexpr wchar_t kSpeakers = 0xE7F5;

const audio::OutputDevice* Find(const audio::OutputList& list, const std::wstring& id) {
    const auto it = std::find_if(list.begin(), list.end(), [&](const audio::OutputDevice& d) { return d.id == id; });
    return it == list.end() ? nullptr : &*it;
}

}  // namespace

AppDevice DeviceOf(const std::vector<DWORD>& pids, const audio::Routes& routes) {
    AppDevice device;
    for (const DWORD pid : pids) {
        const auto route = routes.find(pid);
        if (route == routes.end()) continue;
        if (device.known && route->second != device.id) device.mixed = true;
        if (device.id.empty()) device.id = route->second;
        device.known = true;
    }
    return device;
}

DeviceFace FaceOf(const AppDevice& device, const audio::OutputList& devices, const audio::OutputList& named) {
    using State = DeviceFace::State;
    if (device.id.empty()) return {State::Default, kSpeakers, Tr(Str::OutputDeviceDefault)};
    if (const audio::OutputDevice* d = Find(devices, device.id)) return {State::Own, audio::Glyph(d->form), Tr(Str::PlaysOn, audio::FullName(*d))};
    if (const audio::OutputDevice* d = Find(named, device.id)) return {State::Away, audio::Glyph(d->form), Tr(Str::DeviceAway, audio::FullName(*d))};
    return {State::Away, kSpeakers, Tr(Str::DeviceDisconnected)};
}

DeviceMenu MenuOf(const AppDevice& device, const audio::OutputList& devices, const audio::OutputList& named) {
    DeviceMenu menu;
    const auto add = [&](ui::Choice choice, const std::wstring& id) {
        if (id == device.id) menu.selected = static_cast<int>(menu.choices.size());
        menu.choices.push_back(std::move(choice));
        menu.ids.push_back(id);
    };
    add({Tr(Str::FollowDefault), kSpeakers}, L"");
    for (const audio::OutputDevice& d : devices) add({audio::OutputName(d, devices), audio::Glyph(d.form)}, d.id);
    if (menu.selected >= 0) return menu;
    const audio::OutputDevice* away = Find(named, device.id);
    if (away) add({audio::OutputName(*away, devices), audio::Glyph(away->form), Tr(Str::Disconnected)}, device.id);
    else add({Tr(Str::DeviceDisconnected), kSpeakers}, device.id);
    return menu;
}

}  // namespace soundhud
