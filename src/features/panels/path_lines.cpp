#include "features/panels/path_lines.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <tuple>

#include "core/tr.h"

namespace soundhud {

namespace {

template <typename List>
auto FindId(List& list, const std::wstring& id) {
    return std::find_if(list.begin(), list.end(), [&](const auto& d) { return d.id == id; });
}

// An app with the devices its lines go to, by id, until it is clear which of those are shown.
struct Drawn {
    PathApp app;
    std::map<std::wstring, PathApp::Line> lines;
};

// Puts the devices and the apps in order, and the lines between them.
PathSide Assemble(std::vector<Drawn> drawn, const audio::DeviceList& devices, const std::map<std::wstring, std::wstring>& notes) {
    PathSide side;
    std::map<std::wstring, size_t> places;
    for (const audio::Device& d : devices) {
        const auto note = notes.find(d.id);
        const bool used = std::any_of(drawn.begin(), drawn.end(), [&](const Drawn& a) { return a.lines.contains(d.id); });
        if (!used && !d.IsDefault() && note == notes.end()) continue;
        places[d.id] = side.devices.size();
        side.devices.push_back({d, audio::LabelOutput(d, devices), note == notes.end() ? std::wstring() : note->second});
    }
    std::vector<std::pair<double, PathApp>> ranked;
    for (Drawn& a : drawn) {
        double middle = 0;
        for (const auto& [id, line] : a.lines) {
            const auto place = places.find(id);
            if (place == places.end()) continue;  // the device has just gone, and its sessions go in a moment
            a.app.lines.push_back({place->second, line.on, line.call});
            middle += static_cast<double>(place->second);
        }
        if (a.app.lines.empty()) continue;
        std::sort(a.app.lines.begin(), a.app.lines.end(), [](const auto& x, const auto& y) { return x.device < y.device; });
        ranked.emplace_back(middle / static_cast<double>(a.app.lines.size()), std::move(a.app));
    }
    std::sort(ranked.begin(), ranked.end(), [](const auto& x, const auto& y) {
        return std::tie(x.first, x.second.system, x.second.name, x.second.key) < std::tie(y.first, y.second.system, y.second.name, y.second.key);
    });
    for (auto& [middle, app] : ranked) side.apps.push_back(std::move(app));
    return side;
}

// One below the other without a gap of more than `gap`.
std::vector<float> Stacked(const std::vector<float>& heights, float gap) {
    std::vector<float> tops;
    float y = 0;
    for (const float h : heights) {
        tops.push_back(y);
        y += h + gap;
    }
    return tops;
}
float LengthOf(const std::vector<float>& heights, float gap) {
    return heights.empty() ? 0 : std::accumulate(heights.begin(), heights.end(), gap * static_cast<float>(heights.size() - 1));
}

// Each with its middle where it is wanted (NaN: nowhere in particular), as far as the order and `room` allow.
std::vector<float> Pulled(const std::vector<float>& heights, float gap, const std::vector<float>& wanted, float room) {
    std::vector<float> tops(heights.size());
    float least = 0;
    for (size_t i = 0; i < heights.size(); ++i) {
        tops[i] = std::isnan(wanted[i]) ? least : std::max(least, std::round(wanted[i] - heights[i] / 2));
        least = tops[i] + heights[i] + gap;
    }
    float most = room;
    for (size_t i = heights.size(); i-- > 0;) {
        tops[i] = std::min(tops[i], most - heights[i]);
        most = tops[i] - gap;
    }
    return tops;
}

}  // namespace

bool PathApp::On() const {
    return std::any_of(lines.begin(), lines.end(), [](const Line& l) { return l.on; });
}

Paths PathsOf(const PathFacts& facts) {
    Paths paths;

    std::vector<std::wstring> sounding;
    for (const audio::Session& s : facts.sessions.sessions)
        if (s.active) sounding.push_back(s.device);
    const std::vector<audio::CallQuality> calls = audio::CallQualityAmong(facts.headsets, facts.inputs, facts.recorders, sounding);
    std::map<std::wstring, std::wstring> heard, spoken;  // what to write on an output and on a recording device
    for (const audio::CallQuality& c : calls) {
        heard[c.output] = Tr(Str::CallQuality);
        if (paths.instead.empty()) paths.instead = c.instead;
        std::wstring names;
        for (const audio::Recorder& r : facts.recorders)
            if (std::find(c.holders.begin(), c.holders.end(), r.key) != c.holders.end()) names += (names.empty() ? L"" : Tr(Str::ListSeparator)) + r.name;
        if (!names.empty()) spoken[c.input] = Tr(Str::MicrophoneInUseBy, names);
    }

    std::vector<Drawn> playing;
    for (const audio::Program& p : facts.sessions.programs) {
        Drawn a{{p.key, p.system ? Tr(Str::SystemSounds) : p.name, p.path, p.system, {}, {}, {}}, {}};
        for (const bool active : {true, false}) {
            for (const size_t i : p.sessions) {
                const audio::Session& s = facts.sessions.sessions[i];
                if (s.active != active) continue;
                if (!p.system && std::find(a.app.pids.begin(), a.app.pids.end(), s.pid) == a.app.pids.end()) a.app.pids.push_back(s.pid);
                const auto device = FindId(facts.outputs, s.device);
                if (device == facts.outputs.end() || (p.system && !active && !device->IsDefault())) continue;
                a.lines[s.device].on |= active && !s.muted && s.volume > 0;
            }
        }
        a.app.own = DeviceOf(a.app.pids, facts.routes);
        playing.push_back(std::move(a));
    }
    paths.playing = Assemble(std::move(playing), facts.outputs, heard);

    std::vector<Drawn> recording;
    for (const audio::Recorder& r : facts.recorders) {
        Drawn a{{r.key, r.name, r.path, false, {r.pid}, {}, {}}, {}};
        for (const std::wstring& id : r.devices) {
            const bool call = std::any_of(calls.begin(), calls.end(), [&](const audio::CallQuality& c) {
                return c.input == id && std::find(c.holders.begin(), c.holders.end(), r.key) != c.holders.end();
            });
            a.lines[id] = {0, true, call};
        }
        recording.push_back(std::move(a));
    }
    paths.recording = Assemble(std::move(recording), facts.inputs, spoken);
    return paths;
}

PathPlaces PlacePaths(const PathSide& side, float width, const std::vector<float>& heights, const PathWindow& window) {
    // Between the columns there is room enough for a line to be followed with the eye, and more where there is more.
    constexpr float kWidest = 260;
    const float least = std::clamp(width * 0.2f, 48.0f, 88.0f), both = std::max(0.0f, width - least);
    const float app = std::min(kWidest, std::floor(both * 0.47f)), device = std::min(kWidest, std::floor(both - both * 0.47f));

    const size_t apps = side.apps.size(), devices = side.devices.size();
    const std::vector<float> rows(apps, kAppHeight);
    const float left = LengthOf(rows, kAppGap), right = LengthOf(heights, kDeviceGap);
    PathPlaces places;
    places.height = std::max(left, right);

    // The middle of what it has lines to, for each of `count`.
    const auto middles = [&](size_t count, const std::vector<float>& tops, const std::vector<float>& high, bool ofApps) {
        std::vector<float> sum(count, 0), lines(count, 0);
        for (size_t a = 0; a < apps; ++a)
            for (const PathApp::Line& l : side.apps[a].lines) {
                const size_t to = ofApps ? a : l.device, from = ofApps ? l.device : a;
                sum[to] += tops[from] + high[from] / 2;
                ++lines[to];
            }
        for (size_t i = 0; i < count; ++i) sum[i] = lines[i] > 0 ? sum[i] / lines[i] : std::nanf("");
        return sum;
    };
    std::vector<float> appTops, deviceTops;
    if (left >= right) {
        appTops = Stacked(rows, kAppGap);
        std::vector<float> wanted = middles(devices, appTops, rows, false);
        for (size_t d = 0; d < devices; ++d) {
            if (std::isnan(wanted[d])) continue;
            float first = places.height, last = 0;  // of its apps
            for (size_t a = 0; a < apps; ++a)
                for (const PathApp::Line& l : side.apps[a].lines)
                    if (l.device == d) first = std::min(first, appTops[a] + kAppHeight / 2), last = std::max(last, appTops[a] + kAppHeight / 2);
            constexpr float kEdge = 6;  // of the window
            const float top = window.top + heights[d] / 2 + kEdge, bottom = std::max(top, window.bottom - heights[d] / 2 - kEdge);
            wanted[d] = std::clamp(std::clamp(wanted[d], top, bottom), first, last);
        }
        deviceTops = Pulled(heights, kDeviceGap, wanted, places.height);
    } else {
        deviceTops = Stacked(heights, kDeviceGap);
        appTops = Pulled(rows, kAppGap, middles(apps, deviceTops, heights, true), places.height);
    }
    for (size_t i = 0; i < apps; ++i) places.apps.push_back({0, appTops[i], app, kAppHeight});
    for (size_t i = 0; i < devices; ++i) places.devices.push_back({width - device, deviceTops[i], device, heights[i]});
    return places;
}

int Crossings(const PathSide& side) {
    int crossings = 0;
    for (size_t a = 0; a < side.apps.size(); ++a)
        for (size_t b = a + 1; b < side.apps.size(); ++b)
            for (const PathApp::Line& x : side.apps[a].lines)
                for (const PathApp::Line& y : side.apps[b].lines) crossings += x.device > y.device;
    return crossings;
}

}  // namespace soundhud
