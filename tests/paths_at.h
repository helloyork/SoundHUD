// The panel Audio paths with nothing real behind it: for its tests, and for the tool that draws it.
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fake_outputs.h"
#include "fake_routes.h"
#include "features/panels/paths_panel.h"
#include "panel_stage.h"

class FakeHeadsets : public mixbar::audio::Headsets {
public:
    mixbar::audio::HeadsetList list;
    int looks = 0;

    void Tell() {
        std::erase_if(watchers_, [](const auto& w) { return w.expired(); });
        const auto all = watchers_;
        for (const auto& weak : all)
            if (const auto w = weak.lock()) (*w)(list);
    }
    size_t Watchers() const {
        return static_cast<size_t>(std::count_if(watchers_.begin(), watchers_.end(), [](const auto& w) { return !w.expired(); }));
    }
    std::shared_ptr<void> Watch(std::function<void(const mixbar::audio::HeadsetList&)> changed) override {
        auto watcher = std::make_shared<std::function<void(const mixbar::audio::HeadsetList&)>>(std::move(changed));
        watchers_.push_back(watcher);
        return watcher;
    }
    void LookAgain() override { ++looks; }

private:
    std::vector<std::weak_ptr<std::function<void(const mixbar::audio::HeadsetList&)>>> watchers_;
};

struct PathsAt {
    std::shared_ptr<FakeSessions> playing = std::make_shared<FakeSessions>(), recording = std::make_shared<FakeSessions>();
    std::shared_ptr<FakeOutputs> outputs = std::make_shared<FakeOutputs>(), inputs = std::make_shared<FakeOutputs>();
    std::shared_ptr<FakeRoutes> routes = std::make_shared<FakeRoutes>();
    std::shared_ptr<FakeHeadsets> headsets = std::make_shared<FakeHeadsets>();

    FakeSessions::Session& Play(const std::wstring& path, const std::wstring& name, DWORD pid, const std::wstring& device, bool active = true) {
        return Add(*playing, path, name, pid, device, active);
    }
    void Record(const std::wstring& path, const std::wstring& name, DWORD pid, const std::wstring& device) { Add(*recording, path, name, pid, device, true); }

    std::unique_ptr<mixbar::Panel> Make(mixbar::Services& services) const {
        for (const FakeSessions::Session& s : playing->world)
            if (!s.system) routes->programs[s.pid] = s.path;
        if (routes->devices.empty()) routes->devices = outputs->devices;
        return mixbar::MakePathsPanel(services, {playing, std::make_shared<mixbar::audio::Recorders>(recording),
                                                 std::make_shared<mixbar::Outputs>(services, outputs), std::make_shared<mixbar::Inputs>(services, inputs),
                                                 routes, headsets});
    }
    // Everything that watches hears how it is.
    void Tell() const {
        outputs->Tell();
        inputs->Tell();
        headsets->Tell();
        playing->Pump();
        recording->Pump();
    }

private:
    static FakeSessions::Session& Add(FakeSessions& to, const std::wstring& path, const std::wstring& name, DWORD pid, const std::wstring& device, bool active) {
        FakeSessions::Session& s = to.Play(path, pid, device);
        s.name = name;
        s.volume = 1;
        s.active = active;
        return s;
    }
};
