// Who is recording: the programs that have a stream open on a recording device at this moment, whether or not
// anybody says something. They are found, named and grouped as in sessions.h: a helper counts as the program it works for.
//
// Never SoundHUD itself. Not in the list either: programs that record what is played (they listen to an output), and what a
// driver or a virtual device does below Windows.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "audio/sessions.h"

namespace soundhud::audio {

struct Recorder {
    std::wstring key;   // Program::key
    std::wstring name;  // "Google Chrome"
    std::wstring path;  // the executable, for its icon
    DWORD pid = 0;      // the process that answers for it
    std::vector<std::wstring> devices;  // InputDevice::id of each it records from
    bool operator==(const Recorder&) const = default;
};
using RecorderList = std::vector<Recorder>;

// From the sessions there are on recording devices: the programs with an active one, by name. Pure.
RecorderList RecordersIn(const Listing& list);

// Make one and keep it: it costs nothing while nobody watches. UI thread only.
class Recorders {
public:
    explicit Recorders(std::shared_ptr<Sessions> sessions = OpenRecordingSessions()) : sessions_(std::move(sessions)) {}

    // Calls `changed` with the list as soon as it has been read, and again each time a program starts or stops
    // recording or goes to another device, until what is returned is destroyed. Windows tells when; nothing is asked
    // over and over.
    [[nodiscard]] std::shared_ptr<void> Watch(std::function<void(const RecorderList&)> changed);

private:
    std::shared_ptr<Sessions> sessions_;
};

}  // namespace soundhud::audio
