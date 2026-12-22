#include "widgets/sound_widget.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "core/log.h"
#include "ui/layout.h"
#include "ui/theme.h"
#include "widgets/ink_lines.h"
#include "widgets/setting_lines.h"

namespace soundhud::widgets {

// ---------------------------------------------------------------- one that runs

SoundWidget::SoundWidget(const SoundParts& parts, std::shared_ptr<SoundFollower> sound, const json::Value& settings, Ground ground)
    : parts_(parts), sound_(std::move(sound)), settings_(LoadSound(settings)), ground_(ground) {
    Listen();
}

std::unique_ptr<ui::View> SoundWidget::CreateView(bool fades) {
    Views views = MakeView();
    view_ = views.sound;
    fades_ = fades;
    quiet_ = view_->Quiet();
    view_->onQuietChanged = [this] {
        quiet_ = view_->Quiet();
        if (settings_.Fades()) ui::Call(onChanged);
    };
    Show();
    LetGo();
    return std::move(views.all);
}

void SoundWidget::DestroyView() {
    if (view_) view_->onQuietChanged = view_->onStill = nullptr;
    view_ = nullptr;
}

void SoundWidget::Show() {
    if (!view_) return;
    ShowLook(settings_.inks, ground_);
    view_->SetGone(fades_ && settings_.Fades() ? SoundView::kQuiet + kFadeAway + 0.1 : 1e9);
}

void SoundWidget::Apply(const json::Value& settings, Ground ground) {
    const SoundSettings before = std::exchange(settings_, LoadSound(settings));
    ground_ = ground;
    if (Take(settings) && view_) view_->SoundChanged();
    Show();
    if (settings_.program != before.program || settings_.microphone != before.microphone) Listen();
    if (settings_.Fades() != before.Fades()) ui::Call(onChanged);
}

Widget::Status SoundWidget::GetStatus() const {
    if (!ear_ || (!settings_.program.empty() && ear_->State().ended)) return {Tr(Str::WaitingForPlayback)};
    const audio::CaptureState& state = ear_->State();
    const bool microphone = settings_.microphone;
    switch (state.kind) {
    case audio::CaptureState::Kind::NoDevice: return {Tr(microphone ? Str::NoMicrophone : Str::NoOutputDevices)};
    case audio::CaptureState::Kind::InUse: return {Tr(microphone ? Str::MicrophoneInExclusiveUse : Str::DeviceInExclusiveUse)};
    case audio::CaptureState::Kind::NoPermission: return {Tr(Str::NoMicrophonePermission)};
    case audio::CaptureState::Kind::Unsupported: return {Tr(Str::CannotCaptureOneApp)};
    case audio::CaptureState::Kind::Failed:
        return {Tr(Str::CouldNotGetAudio), Tr(Str::ErrorNumber, Fmt(L"0x%08X", static_cast<unsigned>(state.error)))};
    case audio::CaptureState::Kind::Starting:
    case audio::CaptureState::Kind::Recording: break;
    }
    if (state.silenced) return {Tr(Str::CaptureMutedByAnotherApp)};
    return {};
}

void SoundWidget::Listen() {
    listing_.reset();
    Hush();
    pid_ = 0;
    if (settings_.microphone) return Hear({.kind = audio::CaptureSource::Kind::DefaultInput});
    if (settings_.program.empty()) return Hear({});
    sound_->ring = nullptr;
    Again();
    Find(0);
}

void SoundWidget::Hear(const audio::CaptureSource& source) {
    Hush();
    pid_ = source.pid;
    ear_ = parts_.hearing.listen(source, [this] { Heard(); });
    sound_->ring = ear_->Sound();
    if (pid_)
        end_ = parts_.sessions->WhenAllEnd(pid_, [this] {
            over_ = true;
            LetGo();
        });
    Again();
}

// Nobody is listened to any more.
void SoundWidget::Hush() {
    end_.reset();
    over_ = false;
    if (view_) view_->onStill = nullptr;
    ear_.reset();
}

// The program and all it had started have exited. What is still to be seen of their sound goes its way, and then there is
// nothing left to listen for: only the sessions tell when the program is back.
void SoundWidget::LetGo() {
    if (!over_) return;
    if (view_) {
        view_->onStill = [this] { Forget(); };
        return;
    }
    Forget();
}

void SoundWidget::Forget() {
    Hush();
    sound_->ring = nullptr;
    Again();
    if (!listing_) Find(pid_);
}

// The sound is another one.
void SoundWidget::Again() {
    sound_->Restart();
    if (view_) view_->SoundChanged();
    ui::Call(onChanged);
}

// The state of the recording has changed. When the process has exited, what it started may still play, so that is
// listened to until the program is found again.
void SoundWidget::Heard() {
    if (pid_ && ear_->State().ended && !listing_) Find(pid_);
    ui::Call(onChanged);
}

// Follows the sessions until the program has a process that can be listened to.
void SoundWidget::Find(DWORD exited) {
    listing_ = parts_.sessions->Subscribe([this, exited](const audio::Listing& list) {
        const DWORD pid = audio::ProcessOf(list, settings_.program, exited);
        if (!pid) return;
        listing_.reset();
        Hear({audio::CaptureSource::Kind::Program, {}, pid});
    });
}

// ---------------------------------------------------------------- its settings

namespace {

// Everything, the microphone, or one of the programs that have a session now.
class SourceList : public ui::DropDown {
public:
    SourceList(audio::Sessions& sessions, const SoundSettings& now) : chosen_{now.program, now.programName, now.microphone} {
        SetCompact(true);
        Show();
        listing_ = sessions.Subscribe([this](const audio::Listing& list) {
            list_ = list;
            Show();
        });
        onSelect = [this](int i) {
            chosen_ = sources_[static_cast<size_t>(i)];
            ui::Call(onSource, chosen_.key, chosen_.name, chosen_.microphone);
            Show();
        };
    }
    std::function<void(const std::wstring& program, const std::wstring& name, bool microphone)> onSource;

private:
    struct Source {
        std::wstring key, name;
        bool microphone = false;
        bool operator==(const Source&) const = default;
    };

    void Show() {
        if (IsOpen()) return;  // another list would close it under the pointer
        std::vector<Source> sources;
        for (const audio::Program& p : list_.programs)
            if (!p.system && p.pid) sources.push_back({p.key, p.name});
        std::ranges::stable_sort(sources, [](const Source& a, const Source& b) {
            return CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE, a.name.c_str(), -1, b.name.c_str(), -1, nullptr,
                                   nullptr, 0) == CSTR_LESS_THAN;
        });
        sources.insert(sources.begin(), {Source{}, Source{.microphone = true}});
        auto at = std::ranges::find_if(sources, [this](const Source& s) { return s.key == chosen_.key && s.microphone == chosen_.microphone; });
        if (at == sources.end()) at = sources.insert(at, chosen_);  // not there at the moment, and still the one
        std::vector<ui::Choice> choices;
        for (const Source& s : sources) choices.push_back({s.microphone ? Tr(Str::Microphone) : s.key.empty() ? Tr(Str::SystemAudio) : s.name});
        const int selected = static_cast<int>(at - sources.begin());
        sources_ = std::move(sources);
        SetTip(Tr(Str::SourceIs, choices[static_cast<size_t>(selected)].text));  // a long name is cut short
        SetChoices(std::move(choices));
        SetSelected(selected);
    }

    Source chosen_;
    audio::Listing list_;
    std::vector<Source> sources_;  // in the order of the choices
    std::unique_ptr<audio::Subscription> listing_;
};

}  // namespace

std::vector<std::wstring> SoundType::NotStyle() const { return NotStyleOfSound(); }

std::wstring SoundType::Summary(const json::Value& settings) const {
    const SoundSettings sound = LoadSound(settings);
    if (sound.microphone) return Tr(Str::Microphone);
    return sound.program.empty() ? Tr(Str::SystemAudio) : sound.programName;
}

void SoundType::AddControls(const CardParts& to, const json::Value& settings, Changed changed) {
    const auto now = std::make_shared<CardSettings>(settings, std::move(changed));
    const SoundSettings sound = LoadSound(settings);

    auto& source = to.bar.Add<SourceList>(*parts_.sessions, sound);
    source.onSource = [now](const std::wstring& program, const std::wstring& name, bool microphone) {
        now->Set({{L"program", program}, {L"programName", name}, {L"microphone", microphone}});
    };

    if (const std::vector<Style> styles = Styles(); !styles.empty()) AddStyles(to.style, *this, now, styles, [this](json::Value* its) { Plain(its); });
    AddInkLines(to.color, now);
    AddLines(to, now);

    auto& fade = AddSwitch(to.behavior, Tr(Str::FadeWhenSilent), sound.fade, [now](bool on) { now->Set(L"fade", on); });
    now->Follow([&fade](const json::Value& all) { fade.SetEnabled(!LoadSound(all).microphone); });
}

}  // namespace soundhud::widgets
