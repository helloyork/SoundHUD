// The devices that apps have of their own, made up for a test. As in Windows, all processes of one executable have the
// same. Nothing is answered before Finish, if the test wants it so.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "audio/app_routes.h"

class FakeRoutes : public soundhud::audio::AppRoutes {
public:
    using RoutesNow = soundhud::audio::RoutesNow;

    std::map<DWORD, std::wstring> programs;       // which executable a process is of
    std::map<std::wstring, std::wstring> kept;    // the device of an executable; none: the default
    soundhud::audio::OutputList devices;            // those Windows has a name for, there or not
    bool possible = true;
    bool refuse = false;
    bool wait = false;
    int reads = 0;
    std::vector<std::pair<std::vector<DWORD>, std::wstring>> sets;

    void Finish() {
        std::vector<std::function<void()>> work;
        work.swap(work_);
        for (const auto& w : work) w();
    }

    void Read(std::vector<DWORD> pids, std::function<void(const RoutesNow&)> done) override {
        ++reads;
        Later([this, pids, done] { done(Now(pids)); });
    }
    void Set(std::vector<DWORD> pids, std::wstring device, std::function<void(bool, const RoutesNow&)> done) override {
        sets.emplace_back(pids, device);
        Later([this, pids, device, done] {
            if (!refuse)
                for (const DWORD pid : pids)
                    if (programs.contains(pid)) kept[programs[pid]] = device;
            done(!refuse, Now(pids));
        });
    }

private:
    RoutesNow Now(const std::vector<DWORD>& pids) {
        RoutesNow now;
        now.possible = possible;
        if (!possible) return now;
        for (const DWORD pid : pids) {
            if (!programs.contains(pid)) continue;
            const std::wstring id = kept[programs[pid]];
            now.routes[pid] = id;
            for (const soundhud::audio::OutputDevice& d : devices)
                if (d.id == id) now.named.push_back(d);
        }
        return now;
    }
    void Later(std::function<void()> work) {
        if (wait) work_.push_back(std::move(work));
        else work();
    }

    std::vector<std::function<void()>> work_;
};
