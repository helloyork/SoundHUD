// What the picture of the panel Audio paths shows, and where in it: the apps at the left, the devices at the right, and a
// line for each app and device that have to do with each other. It decides, words and measures, and draws nothing, so that
// it can be tested without sound and without a screen.
#pragma once

#include <string>
#include <vector>

#include "audio/app_routes.h"
#include "audio/bluetooth.h"
#include "audio/recorders.h"
#include "audio/sessions.h"
#include "features/panels/app_devices.h"
#include "ui/geometry.h"

namespace soundhud {

struct PathApp {
    std::wstring key;   // audio::Program::key
    std::wstring name;
    std::wstring path;  // the executable, for its icon; empty for the system sounds
    bool system = false;
    std::vector<DWORD> pids;  // of its sessions, those that play first
    AppDevice own;            // the output device Windows keeps for it; unknown for one that records

    struct Line {
        size_t device = 0;  // index into PathSide::devices
        bool on = false;    // sound runs along it, and can be heard; else the app has the device open and is silent
        bool call = false;  // this one keeps a headset in the format of a call
        bool operator==(const Line&) const = default;
    };
    std::vector<Line> lines;  // never empty

    bool On() const;  // one of them is
    bool operator==(const PathApp&) const = default;
};

struct PathDevice {
    audio::Device device;
    audio::OutputLabel label;
    std::wstring note;  // what is the matter with it: "Call quality"
    bool operator==(const PathDevice&) const = default;
};

// The apps that play and the devices they play on, or the apps that record and what they record from.
struct PathSide {
    std::vector<PathApp> apps;        // those of one device together, in the order of the devices, so that few lines cross
    std::vector<PathDevice> devices;  // those with a line, the default one, and one with a note; in their usual order
    bool operator==(const PathSide&) const = default;
};

struct Paths {
    PathSide playing, recording;
    std::wstring instead;  // the recording device that would end a call format if it became the default, if there is one
    bool operator==(const Paths&) const = default;
};

// What is known. A program plays on a device while it has a session there. The system sounds have one on every device, so
// they are shown where they go, which is the default device, and where they sound.
struct PathFacts {
    audio::Listing sessions;
    audio::Routes routes;
    audio::OutputList outputs;
    audio::RecorderList recorders;
    audio::InputList inputs;
    audio::HeadsetList headsets;
};
Paths PathsOf(const PathFacts& facts);

// ---- where it all goes

struct PathPlaces {
    std::vector<ui::Rect> apps, devices;  // as many as there are, in their order
    float height = 0;
};
inline constexpr float kAppHeight = 34, kAppGap = 4, kDeviceHeight = 48, kDeviceGap = 8;
// The part of a picture that can be seen, when there is more of it than room.
struct PathWindow {
    float top = -1e9f, bottom = 1e9f;
};
// Two columns in this width, whatever is shorter in the middle of where its lines go. `heights` of the devices. A device with
// so many apps that they do not all fit stays in the window as long as one of them does: a line that leads out of sight
// tells nobody anything.
PathPlaces PlacePaths(const PathSide& side, float width, const std::vector<float>& heights, const PathWindow& window = {});
// How many pairs of lines cross each other in that order.
int Crossings(const PathSide& side);

}  // namespace soundhud
