// The app recorder: one app and nothing else, or everything that plays, into a WAV file, from now until it is ended.
//
// How a recording goes on, is seen and ends is in recording.h. The app is all its processes, as App volume groups them, also
// those that begin to play later. When the app exits the file ends there, unless the app is back within ten seconds: then
// the recording goes on in the same file. Of an app from which nothing but digital silence came, no file is left.
//
// The panel (panels/record_panel.h) and the `record` sector both begin and end the one recording there can be. The file
// saved last is in state.json, under `recorder`.
#pragma once

#include <windows.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/sessions.h"
#include "features/app_sound.h"
#include "features/feature.h"
#include "features/push_to_talk.h"
#include "features/recording.h"

namespace soundhud {

inline constexpr wchar_t kAppRecorderGlyph = 0xE93E;  // Streaming

// UI thread only.
class AppRecording {
public:
    static constexpr double kAway = 10;  // seconds the app may be gone

    // Who is recorded.
    struct App {
        std::wstring key;   // audio::Program::key
        std::wstring name;  // "Google Chrome"
        std::wstring path;
        std::vector<DWORD> processes;  // those that answer for its sound now
        bool everything = false;       // no app: all that plays
    };
    struct Parts {
        MakeAppRecorder record;
        After after;
        std::function<double()> now;    // seconds, from any fixed start
        std::function<double()> clock;  // seconds since 1970
        std::function<std::unique_ptr<audio::ProcessFacts>()> processes;

        static Parts Real();
    };
    AppRecording(Services& services, std::shared_ptr<audio::Sessions> sessions, Parts parts);
    ~AppRecording();  // as Close
    AppRecording(const AppRecording&) = delete;
    AppRecording& operator=(const AppRecording&) = delete;

    bool Going() const { return recording_.Going(); }
    bool Busy() const { return recording_.Busy(); }  // also until the file is whole
    double Seconds() const { return recording_.Seconds(); }
    const App& Which() const { return app_; }  // the one that is recorded, or was last
    std::optional<Str> Trouble() const;        // why nothing comes of it at the moment
    // The last seconds as a wave, see audio::Ring::Envelope. Nothing while none goes on.
    double Envelope(double seconds, audio::Column* out, size_t count) const;

    void Begin(App app, HWND window);
    void End(HWND window);
    // What the sector does: begins with the app in front, or ends what goes on.
    void Toggle(HWND foreground);

    // The file saved last, also one from before SoundHUD was started.
    struct File {
        std::wstring path;
        std::wstring what;   // whose sound it is; empty for everything that plays
        double seconds = 0;  // how long
        double at = 0;       // when it was saved, in seconds since 1970
    };
    std::optional<File> Last() const;
    // What else came of the last one, if no other has begun since: why no file was kept, or why it ended by itself.
    const std::optional<ui::Notice>& Said() const { return said_; }

    // Calls `changed` when it begins or ends, when a file was saved or not, and when Trouble is another.
    [[nodiscard]] std::shared_ptr<void> Watch(std::function<void()> changed);
    // Somebody sees to it that what comes of a recording is seen, for as long as this is kept: no notice then.
    [[nodiscard]] std::shared_ptr<void> Tell();

    // SoundHUD exits: ends what is going on, and waits until it is in the file.
    void Close() { recording_.Close(); }

private:
    ui::Ongoing Shown() const;
    void Follow(const audio::Listing& list);
    void Look();
    void Over();
    void Ended(const ui::Notice& said, const Recorder* file);
    void Changed();

    AppRecorder* Now() const { return static_cast<AppRecorder*>(recording_.Now()); }

    Services& services_;
    const std::shared_ptr<audio::Sessions> sessions_;
    const Parts parts_;
    const std::shared_ptr<int> alive_ = std::make_shared<int>();

    App app_;
    bool muted_ = false;  // in the volume mixer
    bool gone_ = false;
    std::unique_ptr<audio::Subscription> listing_;
    std::shared_ptr<void> away_;  // until it ends without the app
    std::optional<ui::Notice> said_;
    std::vector<std::weak_ptr<std::function<void()>>> watchers_;
    std::weak_ptr<int> told_;
    soundhud::Recording recording_;
};

// The app as it is recorded, from a list of the sessions. Nobody, without processes, if it has none.
AppRecording::App AppIn(const audio::Listing& list, const std::wstring& key);
// Windows' own shell started everything the user started: whoever records it records all that plays.
bool CanBeRecordedAlone(const std::wstring& path);

std::shared_ptr<AppRecording> RegisterAppRecording(Services& services, Actions& actions, std::shared_ptr<audio::Sessions> sessions);
// The same with parts of one's own, for tests.
std::shared_ptr<AppRecording> RegisterAppRecording(Services& services, Actions& actions, std::shared_ptr<audio::Sessions> sessions,
                                                   AppRecording::Parts parts);

}  // namespace soundhud
