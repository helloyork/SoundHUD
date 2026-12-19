#include "features/app_recording.h"

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <utility>

#include "audio/programs.h"
#include "core/log.h"
#include "core/tr.h"
#include "ui/notice_card.h"

namespace soundhud {

using Kind = audio::CaptureState::Kind;
using Tone = ui::Notice::Tone;

namespace {

constexpr wchar_t kSilent = 0xE992;  // Volume0
constexpr wchar_t kSection[] = L"recorder", kLast[] = L"last";

Str WhyNothingComes(Kind kind) {
    switch (kind) {
    case Kind::NoDevice: return Str::NoOutputDevices;
    case Kind::InUse: return Str::DeviceInExclusiveUse;
    case Kind::Unsupported: return Str::CannotRecordOneApp;
    default: return Str::CouldNotRecord;
    }
}

// The key that the sessions of this program will have once it plays (audio::Session::program).
std::wstring KeyOf(const audio::Target& program) {
    if (program.path.empty()) return Fmt(L"pid:%u", program.pid);
    std::wstring key = program.path;
    for (wchar_t& c : key) c = static_cast<wchar_t>(std::towlower(c));
    return key;
}

}  // namespace

bool CanBeRecordedAlone(const std::wstring& path) { return !audio::IsExplorer(path); }

AppRecording::App AppIn(const audio::Listing& list, const std::wstring& key) {
    AppRecording::App app;
    for (const audio::Session& s : list.sessions) {
        if (s.system || !s.owner || s.program != key) continue;
        if (app.processes.empty()) app = {key, s.name, s.ownerPath, {}};
        if (std::ranges::find(app.processes, s.owner) == app.processes.end()) app.processes.push_back(s.owner);
    }
    return app;
}

AppRecording::Parts AppRecording::Parts::Real() {
    return {AppToFile(), WindowsAfter(), [] { return static_cast<double>(audio::Now()) / audio::kSecond; },
            [] { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); },
            [] { return std::make_unique<audio::RunningProcesses>(); }};
}

AppRecording::AppRecording(Services& services, std::shared_ptr<audio::Sessions> sessions, Parts parts)
    : services_(services),
      sessions_(std::move(sessions)),
      parts_(std::move(parts)),
      recording_(services, {L"app recorder", ui::Going::App, Str::RecordingSaved, Str::NothingRecorded, kAppRecorderGlyph, kAppRecorderGlyph},
                 {.shows = [this] { return Shown(); },
                  .news = [this] { Look(); },
                  .hopeless = [](const audio::CaptureState& state) { return Tr(WhyNothingComes(state.kind)); },
                  .over = [this] { Over(); },
                  .ended = [this](const ui::Notice& said, const Recorder* file) { Ended(said, file); }},
                 parts_.now) {}

AppRecording::~AppRecording() { Close(); }

std::optional<Str> AppRecording::Trouble() const {
    if (!Going()) return std::nullopt;
    const audio::CaptureState& state = Now()->State();
    if (!ComesIn(state.kind)) return WhyNothingComes(state.kind);
    if (gone_) return Str::Closed;
    if (muted_) return Str::Muted;
    if (state.silenced) return Str::RecordingMutedByAnotherApp;
    return std::nullopt;
}

ui::Ongoing AppRecording::Shown() const {
    return {.title = Str::SystemAudio, .trouble = Trouble(), .name = app_.name};
}

double AppRecording::Envelope(double seconds, audio::Column* out, size_t count) const {
    if (Going()) return Now()->Envelope(seconds, out, count);
    std::fill(out, out + count, audio::Column{});
    return 0;
}

void AppRecording::Begin(App app, HWND window) {
    if (recording_.Closed() || recording_.Busy()) return;
    app_ = std::move(app);
    muted_ = gone_ = false;
    said_.reset();
    Log(L"app recorder: %ls (%zu processes)", app_.everything ? L"everything that plays" : app_.name.c_str(), app_.processes.size());
    recording_.Begin(window, Tr(Str::RecordingFileOf, app_.everything ? Tr(Str::SystemAudio) : app_.name),
                     [this](RecordingFileName name, std::function<void()> changed) -> std::unique_ptr<Recorder> {
                         return parts_.record(WhomToRecord({}, app_.processes, *parts_.processes()).add, std::move(name), std::move(changed));
                     });
    // Who plays is followed for as long as it goes on: the app may be started again, or begin to play with another process.
    if (recording_.Going() && !app_.everything)
        listing_ = sessions_->Subscribe([this](const audio::Listing& list) { Follow(list); });
    Changed();
}

void AppRecording::End(HWND window) { recording_.End(window); }

void AppRecording::Toggle(HWND foreground) {
    if (recording_.Busy() || recording_.Closed()) return End(foreground);
    sessions_->Read(foreground, [this, alive = std::weak_ptr<int>(alive_), foreground](const audio::Listing& list) {
        if (alive.expired() || recording_.Busy()) return;
        const audio::Target& front = list.front;
        if (!front || !CanBeRecordedAlone(front.path)) {
            Log(L"app recorder: no app in front");
            services_.notices.Show({.title = Tr(Str::NoAppInFront), .glyph = kSilent, .tone = Tone::Quiet, .window = foreground});
            return;
        }
        // One that has not played yet is recorded all the same, from its first sound on.
        const std::vector<size_t> its = audio::SessionsOf(front, list.sessions);
        App app = its.empty() ? App{} : AppIn(list, list.sessions[its.front()].program);
        if (app.processes.empty()) app = {KeyOf(front), front.name, front.path, {front.pid}};
        Begin(std::move(app), foreground);
    });
}

// The sessions have changed: the app may be somebody else by now.
void AppRecording::Follow(const audio::Listing& list) {
    if (!Going()) return;
    std::vector<DWORD> now;
    bool muted = true;
    for (const audio::Session& s : list.sessions) {
        if (s.system || !s.owner || s.program != app_.key) continue;
        muted = muted && s.muted;
        if (std::ranges::find(now, s.owner) == now.end()) now.push_back(s.owner);
    }
    muted_ = muted && !now.empty();
    app_.processes = std::move(now);
    Look();
    recording_.Show();
}

// Who is to be recorded, and whether anybody is left.
void AppRecording::Look() {
    if (!Going() || app_.everything) return Changed();
    const std::unique_ptr<audio::ProcessFacts> facts = parts_.processes();
    if (const Followed change = WhomToRecord(Now()->Processes(), app_.processes, *facts); !change.add.empty() || !change.drop.empty()) {
        for (const DWORD pid : change.add) Log(L"app recorder: from now on process %u too", pid);
        for (const DWORD pid : change.drop) Log(L"app recorder: no longer process %u", pid);
        Now()->Follow(change);
    }
    // One that has exited may have left others behind that play for the app.
    const bool gone = app_.processes.empty() && std::ranges::all_of(Now()->Processes(), &RecordedProcess::ended);
    if (std::exchange(gone_, gone) != gone) {
        Log(L"app recorder: %ls %ls", app_.name.c_str(), gone ? L"has exited" : L"is back");
        Now()->Hold(gone);
        away_ = gone ? parts_.after(kAway, [this] {
            const std::shared_ptr<void> timer = std::exchange(away_, nullptr);  // this is called from it
            End(nullptr);
        }) : nullptr;
    }
    Changed();
}

void AppRecording::Over() {
    listing_.reset();
    away_.reset();
    Changed();
}

void AppRecording::Ended(const ui::Notice& said, const Recorder* file) {
    if (file) {
        json::Value last = json::Value::Object();
        last.Set(L"path", file->Path());
        if (!app_.everything) last.Set(L"what", app_.name);
        last.Set(L"seconds", file->Seconds());
        last.Set(L"at", parts_.clock());
        services_.state.Section(kSection).Set(kLast, std::move(last));
        if (recording_.Closed()) services_.state.Save();
        else services_.state.SaveSoon();
    }
    if (recording_.Closed()) return;
    if (!file || file->Error() != ERROR_SUCCESS) said_ = said;
    if (told_.expired()) services_.notices.Show(said);
    Changed();
}

std::optional<AppRecording::File> AppRecording::Last() const {
    const json::Value& last = services_.state.Root()[kSection][kLast];
    const std::wstring path = last[L"path"].AsString();
    if (path.empty()) return std::nullopt;
    return File{path, last[L"what"].AsString(), last[L"seconds"].AsNumber(), last[L"at"].AsNumber()};
}

std::shared_ptr<void> AppRecording::Watch(std::function<void()> changed) {
    auto call = std::make_shared<std::function<void()>>(std::move(changed));
    watchers_.push_back(call);
    return call;
}

std::shared_ptr<void> AppRecording::Tell() {
    std::shared_ptr<int> told = told_.lock();
    if (!told) told_ = told = std::make_shared<int>();
    return told;
}

void AppRecording::Changed() {
    std::erase_if(watchers_, [](const auto& w) { return w.expired(); });
    const auto now = watchers_;
    for (const auto& watcher : now)
        if (const auto call = watcher.lock()) (*call)();
}

// ---------------------------------------------------------------- the sector

namespace {

class RecordApp : public SectorAction {
public:
    explicit RecordApp(std::shared_ptr<AppRecording> recording) : recording_(std::move(recording)) {}
    ~RecordApp() override { recording_->Close(); }  // SoundHUD exits

    wheel::Item Describe(HWND) override {
        if (!recording_->Going()) return {.label = Tr(Str::AppRecorder), .glyph = kAppRecorderGlyph};
        return {.label = Tr(Str::Stop), .glyph = kAppRecorderGlyph, .on = true, .detail = ui::RunningTime(recording_->Seconds())};
    }
    void Run(HWND foreground) override { recording_->Toggle(foreground); }

private:
    const std::shared_ptr<AppRecording> recording_;
};

}  // namespace

std::shared_ptr<AppRecording> RegisterAppRecording(Services& services, Actions& actions, std::shared_ptr<audio::Sessions> sessions,
                                                   AppRecording::Parts parts) {
    const auto recording = std::make_shared<AppRecording>(services, std::move(sessions), std::move(parts));
    actions.Add(L"record", std::make_unique<RecordApp>(recording));
    return recording;
}

std::shared_ptr<AppRecording> RegisterAppRecording(Services& services, Actions& actions, std::shared_ptr<audio::Sessions> sessions) {
    return RegisterAppRecording(services, actions, std::move(sessions), AppRecording::Parts::Real());
}

}  // namespace soundhud
