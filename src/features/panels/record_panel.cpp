#include "features/panels/record_panel.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include "core/tr.h"
#include "core/ui_thread.h"
#include "features/panels/panel_parts.h"
#include "features/panels/time_words.h"
#include "features/replay.h"
#include "ui/notice_card.h"

namespace mixbar {

using namespace ui;

namespace {

constexpr wchar_t kRecord = 0xE7C8, kStop = 0xE71A, kFolder = 0xE838;  // Record, Stop, FolderOpen

constexpr double kShown = 30;     // seconds across the wave
constexpr double kHighlight = 6;  // seconds for which the line of a file just saved is lit
constexpr float kLine = 36;       // the height of the line under the button

bool CanBeChosen(const audio::Program& p) { return !p.system && p.pid && CanBeRecordedAlone(p.path); }

bool ComesBefore(const std::wstring& a, const std::wstring& b) {
    return CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE, a.c_str(), -1, b.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
}

}  // namespace

AppGuess GuessApp(const audio::Listing& list, const audio::Target& front, const std::wstring& heard) {
    std::vector<const audio::Program*> all;
    for (const audio::Program& p : list.programs)
        if (CanBeChosen(p)) all.push_back(&p);
    if (const bool plays = std::ranges::any_of(all, &audio::Program::active); plays) std::erase_if(all, [](const audio::Program* p) { return !p->active; });
    if (all.empty()) return {};
    if (all.size() == 1) return {all.front()->key, all.front()->active};
    const auto with = [&](const std::wstring& key) { return std::ranges::any_of(all, [&](const audio::Program* p) { return p->key == key; }); };
    if (front)
        if (const std::vector<size_t> its = audio::SessionsOf(front, list.sessions); !its.empty() && with(list.sessions[its.front()].program))
            return {list.sessions[its.front()].program, true};
    if (!heard.empty() && with(heard)) return {heard, true};
    const auto loud = [](const audio::Program* p) { return p->muted ? 0 : p->peak * p->volume; };
    const audio::Program* const loudest = *std::ranges::max_element(all, {}, loud);
    if (loud(loudest) >= audio::kAudible) return {loudest->key, true};
    return {(*std::ranges::min_element(all, [](const auto* a, const auto* b) { return ComesBefore(a->name, b->name); }))->key, false};
}

// ---------------------------------------------------------------- the views

namespace {

// The last half minute of what comes in, the newest at the right, as thin lines on one through the middle. While it records that
// one has the accent colour, also in silence. What was there when the recording ended stays, grey.
class RunningWave : public View {
public:
    // `envelope` as audio::Ring::Envelope.
    void Set(const std::function<double(double seconds, audio::Column* out, size_t count)>& envelope) {
        const int width = static_cast<int>(std::lround(Bounds().w * Scale()));
        if (width <= 0) return;
        const int pitch = Pitch(), count = width / pitch + 2;
        columns_.resize(static_cast<size_t>(count));
        seconds_ = kShown * count * pitch / width;
        const int on = static_cast<int>(envelope(seconds_, columns_.data(), columns_.size()) * pitch);
        // On a large panel the wave does not become a wall of colour. Heights are whole pixels, so that nothing is drawn again
        // for less.
        const float most = std::max(std::min(Bounds().h / 2 - 6, std::max(44.0f, Bounds().h * 0.2f)), 1.0f) * Scale();
        std::vector<int> heights;
        for (const audio::Column& c : columns_) {
            const float peak = std::min(1.0f, std::max({-c.low.left, -c.low.right, c.high.left, c.high.right}));
            heights.push_back(peak > 0 ? std::max(1, static_cast<int>(std::lround(most * MeterLength(peak)))) : 0);
        }
        moves_ = std::ranges::any_of(heights, [](int h) { return h > 0; });
        if (recording_ && heights == heights_ && (on == on_ || !moves_)) return;
        recording_ = true;
        heights_ = std::move(heights);
        on_ = on;
        Invalidate();
    }
    void Rest() {
        if (std::exchange(recording_, false)) Invalidate();
    }
    bool Recording() const { return recording_; }
    // Seconds until there is something new to see. Silence does not move, but a sound that begins is to show at once.
    double UntilItMoves() const {
        const float pixels = Bounds().w * Scale();
        return moves_ && pixels > 0 ? std::max(kShown / pixels, 1 / 30.0) : 0.1;
    }

protected:
    Size OnMeasure(Size available) override { return available; }
    void Paint(Canvas& canvas) override {
        const float px = canvas.Pixel(), w = Bounds().w, middle = canvas.Snap(Bounds().h / 2);
        const Color bright = theme::Accent().bright;
        canvas.Fill({0, middle - px, w, 2 * px}, 0, recording_ ? bright.Alpha(0.6f) : White(0.16f));
        const int pitch = Pitch(), thin = std::max(1, static_cast<int>(std::lround(Scale())));
        canvas.PushClip({0, 0, w, Bounds().h});
        for (size_t i = 0; i < heights_.size(); ++i) {
            if (!heights_[i]) continue;
            const float x = w - (static_cast<float>(heights_.size() - i) * static_cast<float>(pitch) + static_cast<float>(on_)) * px;
            const float half = static_cast<float>(heights_[i]) * px;
            canvas.Fill({x, middle - half, static_cast<float>(thin) * px, 2 * half}, static_cast<float>(thin) * px / 2, recording_ ? bright : White(0.30f));
        }
        canvas.PopClip();
    }

private:
    int Pitch() const { return std::max(3, static_cast<int>(std::lround(3 * Scale()))); }  // pixels from one line to the next

    std::vector<audio::Column> columns_;
    std::vector<int> heights_;  // of each line, half of it, in pixels; the newest last
    int on_ = 0;                // pixels the sound has gone on since the last one
    double seconds_ = kShown;
    bool recording_ = false, moves_ = false;
};

// What the line under the button says: the file saved last, or why there is none.
struct LastWords {
    std::wstring first, second, third;
    std::wstring tip;
    std::wstring path;
    bool lit = false, missing = false;
    bool operator==(const LastWords&) const = default;
};

class LastFile : public ListRow {
public:
    LastFile() : ListRow(12) {
        SetPadding({theme::kPadding - 8, 0, 4, 0});
        first_ = &Add<Label>();
        second_ = &Add<Label>();
        second_->SetColor(theme::kTextDim);
        third_ = &Add<Label>();
        third_->SetColor(theme::kTextDim);
        third_->SetGrow(1);
        button_ = &Add<IconButton>(kFolder);
        button_->SetQuiet(true);
        button_->onClick = [this] {
            if (onClick) onClick();
        };
        SetVisible(false);
    }
    void Bind(const LastWords& says, std::function<void()> open) {
        SetVisible(!says.first.empty());
        first_->SetText(says.first);
        first_->SetColor(says.missing ? theme::kTextDim : theme::kText);
        second_->SetText(says.second);
        second_->SetVisible(!says.second.empty());
        third_->SetText(says.third);
        button_->SetTip(Tr(Str::OpenFolder));
        button_->SetEnabled(!says.missing);
        button_->SetVisible(!says.path.empty());
        SetTip(says.tip);
        SetCurrent(says.lit);
        onClick = says.missing || says.path.empty() ? nullptr : std::move(open);
    }

private:
    Label* first_;
    Label* second_;
    Label* third_;
    IconButton* button_;
};

// The wave with what is to be said about it, the button, and the line under the button, where the replay buffer has them too.
// The button never moves: the line has its room also while there is nothing to say.
class RecorderBody : public View {
public:
    RecorderBody() {
        wave = &Add<RunningWave>();
        words = &Add<StateWords>(StateWords::On::Wave);
        // Two buttons in the same place, for each has a glyph of its own.
        record = &Add<Button>(Tr(Str::Record), Button::Kind::Main, kRecord);
        stop = &Add<SayingButton>(Tr(Str::Stop), Button::Kind::Main, kStop);
        stop->SetVisible(false);
        last = &Add<LastFile>();
    }

    RunningWave* wave;
    StateWords* words;
    Button* record;
    SayingButton* stop;
    LastFile* last;

protected:
    Size OnMeasure(Size available) override { return available; }
    void OnLayout() override {
        constexpr float kAbove = 12, kBelow = 8;  // round the button
        const float w = Bounds().w, h = Bounds().h;
        const float line = h - kBelow - kLine, button = line - kBelow - theme::kMainHeight, room = std::max(0.0f, button - kAbove);
        wave->Arrange({1, 0, std::max(0.0f, w - 2), room});  // not over the edge of the panel
        words->Arrange({0, 0, w, room});
        for (Button* b : {record, static_cast<Button*>(stop)}) b->Arrange({theme::kPadding, button, w - 2 * theme::kPadding, theme::kMainHeight});
        last->Arrange({8, line, std::max(0.0f, w - 16), kLine});
    }
};

// ---------------------------------------------------------------- the panel

class RecordPanel : public Panel {
public:
    RecordPanel(Services& services, std::shared_ptr<AppRecording> recording, std::shared_ptr<audio::Sessions> sessions, ReplayOutside outside)
        : Panel(services, {.id = L"record",
                           .title = Str::AppRecorder,
                           .railName = Str::RailAppRecorder,
                           .glyph = kAppRecorderGlyph,
                           .intent = Intent::Capture,
                           .size = {380, 300},
                           .least = {304, 200}}),  // as the replay buffer
          recording_(std::move(recording)),
          sessions_(std::move(sessions)),
          outside_(std::move(outside)) {}

    void Stop() override {
        recording_->End(nullptr);
        byHand_ = false;
        source_ = {};
        missing_.clear();
    }

    std::unique_ptr<View> CreateView() override {
        auto root = std::make_unique<Column>();
        view_.ticker = &root->Add<Ticker>([this] {
            if (!view_.body) return 1.0;
            Refresh();
            return recording_->Going() ? view_.body->wave->UntilItMoves() : SceneTime() < highlightUntil_ ? 1.0 : 60.0;
        });
        view_.body = &root->Add<RecorderBody>();
        view_.body->SetGrow(1);
        view_.body->record->onClick = [this] { Record(); };
        view_.body->stop->onClick = [this] { recording_->End(nullptr); };
        sources_.clear();
        choices_.clear();
        line_.reset();
        Look();
        return root;
    }
    std::unique_ptr<View> CreateBar() override {
        auto bar = std::make_unique<Row>(4.0f);
        view_.source = &bar->Add<DropDown>();
        view_.source->SetCompact(true);
        view_.source->SetMaxWidth(160);
        view_.source->SetGrow(1);  // where there is little room, it is the one that gives way
        view_.source->onSelect = [this](int i) {
            source_ = sources_[static_cast<size_t>(i)];
            byHand_ = true;
            levels_.reset();
            Show();
        };
        return bar;
    }
    void DestroyView() override {
        view_ = {};
        highlightUntil_ = 0;
        seen_ = std::make_shared<int>();  // what was asked is not answered any more
        tells_.reset();
        watch_.reset();
        listing_.reset();
        levels_.reset();
        list_ = {};
    }

    void Refresh() override {
        RecorderBody& b = *view_.body;
        const bool going = recording_->Going();
        if (going) b.wave->Set([this](double seconds, audio::Column* out, size_t count) { return recording_->Envelope(seconds, out, count); });
        else b.wave->Rest();
        b.words->Set(going ? WhatIsWrong() : L"");
        b.stop->SetVisible(going);
        b.record->SetVisible(!going);
        if (going) b.stop->Say(Tr(Str::Stop) + L"  " + RunningTime(recording_->Seconds()));
        ShowSources();
        b.record->SetEnabled(!recording_->Busy() && CanRecord());
        ShowLine();
    }

private:
    // What can be chosen. Without a key: everything that plays.
    struct Source {
        std::wstring key, name;
        bool operator==(const Source&) const = default;
    };

    // ---- What is recorded

    // From now on the panel is seen.
    void Look() {
        seen_ = std::make_shared<int>();
        tells_ = recording_->Tell();
        going_ = recording_->Going();
        if (going_) TakeOver();
        else if (!byHand_) source_ = {};
        outcomeSeen_ = recording_->Said().has_value();  // in a notice, as nobody was looking here
        const std::optional<AppRecording::File> last = recording_->Last();
        lastAt_ = last ? last->at : 0;
        watch_ = recording_->Watch([this] { OnRecording(); });
        first_ = true;
        listing_ = sessions_->Subscribe([this](const audio::Listing& list) {
            list_ = list;
            // One that was chosen and has exited while nobody was looking is not worth keeping.
            if (std::exchange(first_, false) && !going_ && !source_.key.empty() && AppIn(list, source_.key).processes.empty()) {
                byHand_ = false;
                source_ = {};
            }
            Guess();
            Show();
        });
        // Once with the app in front, and with how loud each is.
        sessions_->Read(services_.shell.Foreground(), [this, seen = std::weak_ptr<int>(seen_)](const audio::Listing& list) {
            if (seen.expired()) return;
            list_ = list;
            front_ = list.front;
            sure_ = false;  // who was in front was not known until now
            Guess();
            Show();
        });
    }

    // Chooses an app for the user, until they do it themselves. One that plays stays chosen, whatever else begins to.
    void Guess(const std::wstring& heard = {}) {
        if (byHand_ || recording_->Busy()) return levels_.reset();
        const auto at = std::ranges::find(list_.programs, source_.key, &audio::Program::key);
        if (sure_ && !source_.key.empty() && at != list_.programs.end() && at->active) return levels_.reset();
        const AppGuess guess = GuessApp(list_, front_, heard);
        sure_ = guess.sure;
        source_ = {guess.key, AppIn(list_, guess.key).name};
        if (sure_ || std::ranges::count_if(list_.programs, &audio::Program::active) < 2) return levels_.reset();
        // Several have a stream open and nobody can be heard at the moment: the next one to be heard is the one.
        if (!levels_)
            levels_ = sessions_->SubscribeLevels([this, seen = std::weak_ptr<int>(seen_)](const audio::Levels& levels) {
                const audio::Track* last = nullptr;
                for (const audio::Track& t : levels)
                    if (!t.source->system && !t.levels.empty() && t.levels.back().heard >= audio::kAudible &&
                        (!last || t.levels.back().heard > last->levels.back().heard))
                        last = &t;
                if (!last) return;
                const std::wstring key = last->source->program;
                ui_thread::Post([this, seen, key] {  // this is called from what Guess lets go of
                    if (seen.expired()) return;
                    Guess(key);
                    Show();
                });
            });
    }

    bool CanRecord() const { return source_.key.empty() || !AppIn(list_, source_.key).processes.empty(); }

    void Record() {
        AppRecording::App app;
        if (source_.key.empty()) app.everything = true;
        else app = AppIn(list_, source_.key);
        if (!app.everything && app.processes.empty()) return;
        outcomeSeen_ = false;
        highlightUntil_ = 0;
        recording_->Begin(std::move(app), nullptr);
    }

    void OnRecording() {
        const bool going = recording_->Going();
        if (going && !going_) TakeOver();  // also one that the wheel has begun
        going_ = going;
        const std::optional<AppRecording::File> last = recording_->Last();
        if (const double at = last ? last->at : 0; at != std::exchange(lastAt_, at)) highlightUntil_ = SceneTime() + kHighlight;
        Show();
    }

    // What is chosen is what is being recorded, and stays so afterwards.
    void TakeOver() {
        outcomeSeen_ = false;
        const AppRecording::App& app = recording_->Which();
        source_ = app.everything ? Source{} : Source{app.key, app.name};
        byHand_ = true;
        levels_.reset();
    }

    // In the middle of the wave, while it records: why nothing comes.
    std::wstring WhatIsWrong() const {
        const std::optional<Str> trouble = recording_->Trouble();
        if (!trouble) return {};
        if (*trouble == Str::Closed) return Tr(Str::AppClosed, recording_->Which().name);
        if (*trouble == Str::Muted) return Tr(Str::AppMuted, recording_->Which().name);
        return Tr(*trouble);
    }

    void Open(const std::wstring& path) {
        outside_.find(path, [this, seen = std::weak_ptr<int>(seen_), path](bool there) {
            if (seen.expired() || !view_.body) return;
            if (there) {
                services_.shell.ToggleOverlay();  // the folder would open behind it
                outside_.reveal(path);
            } else {
                missing_ = path;
                Show();
            }
        });
    }

    // ---- What is shown

    double SceneTime() const {
        const Scene* scene = view_.ticker ? view_.ticker->GetScene() : nullptr;
        return scene ? scene->Now() : 0;
    }
    void Show() {
        if (view_.ticker) view_.ticker->Soon();
    }

    // Those that play first, then those that have played, and everything last.
    void ShowSources() {
        view_.source->SetEnabled(!recording_->Busy());
        if (view_.source->IsOpen()) return;  // another list would close it under the pointer
        std::vector<const audio::Program*> programs;
        for (const audio::Program& p : list_.programs)
            if (CanBeChosen(p)) programs.push_back(&p);
        std::ranges::stable_sort(programs, [](const audio::Program* a, const audio::Program* b) {
            return a->active != b->active ? a->active : ComesBefore(a->name, b->name);
        });
        std::vector<Source> sources;
        for (const audio::Program* p : programs) sources.push_back({p->key, p->name});
        if (!source_.key.empty() || !source_.name.empty())
            if (std::ranges::find(sources, source_.key, &Source::key) == sources.end()) sources.push_back(source_);
        sources.push_back({});
        std::vector<Choice> choices;
        for (const Source& s : sources) choices.push_back({s.name.empty() ? Tr(Str::SystemAudio) : s.name});
        const auto at = std::ranges::find(sources, source_.key, &Source::key);
        const int selected = static_cast<int>(at - sources.begin());
        if (sources != sources_ || choices != choices_) {
            sources_ = std::move(sources);
            choices_ = choices;
            view_.source->SetChoices(std::move(choices));
        }
        view_.source->SetSelected(selected);
        view_.source->SetTip(Tr(Str::SourceIs, choices_[static_cast<size_t>(selected)].text));
    }

    // Why the last recording left no file, until that has been seen or another begins; else the file saved last.
    LastWords WhatCameOfIt() const {
        const std::optional<Notice>& said = recording_->Said();
        const std::optional<AppRecording::File> file = recording_->Last();
        const bool news = said && !outcomeSeen_;
        if (news && said->tone == Notice::Tone::Quiet) return {.first = said->title, .third = said->text, .tip = said->text.empty() ? said->title : said->text, .lit = true};
        if (!file) return {};
        const SYSTEMTIME at = ClockAt(file->at), now = ClockAt(outside_.clock());
        const bool today = at.wDay == now.wDay && at.wMonth == now.wMonth && at.wYear == now.wYear;
        const std::wstring everything = Tr(Str::SystemAudio), whose = file->what.empty() ? everything : file->what;
        const bool missing = file->path == missing_;
        // Whose it is only if that is not what is chosen now; and first of all what was the matter.
        const std::wstring about = missing ? Tr(Str::FileNotThere)
                                   : news  ? said->text
                                   : whose != (source_.key.empty() && source_.name.empty() ? everything : source_.name) ? whose
                                                                                                                        : L"";
        return {.first = Tr(Str::Saved),
                .second = today ? OnTheClock(at, now, true) : OnTheDay(at),
                .third = ReplayLength(file->seconds) + (about.empty() ? L"" : L" · " + about),
                .tip = file->path,
                .path = file->path,
                .lit = SceneTime() < highlightUntil_,
                .missing = missing};
    }
    void ShowLine() {
        LastWords says = WhatCameOfIt();
        if (says == line_) return;
        view_.body->last->Bind(says, [this, path = says.path] { Open(path); });
        line_ = std::move(says);
    }

    const std::shared_ptr<AppRecording> recording_;
    const std::shared_ptr<audio::Sessions> sessions_;
    const ReplayOutside outside_;

    Source source_;
    bool byHand_ = false;  // the user has chosen it; until the panel is closed
    bool sure_ = false;    // or else, that it is the one
    std::wstring missing_;       // the path of a file that was looked for and not found
    bool outcomeSeen_ = false;   // what the recording said last
    double lastAt_ = 0;

    // While it is seen.
    std::shared_ptr<int> seen_;
    std::shared_ptr<void> tells_, watch_;
    std::unique_ptr<audio::Subscription> listing_, levels_;
    audio::Listing list_;
    audio::Target front_;
    bool first_ = false;  // no list has come yet
    bool going_ = false;
    double highlightUntil_ = 0;  // on the scene's clock
    struct {
        Ticker* ticker = nullptr;
        RecorderBody* body = nullptr;
        DropDown* source = nullptr;
    } view_;
    std::vector<Source> sources_;  // what view_.source offers
    std::vector<Choice> choices_;
    std::optional<LastWords> line_;
};

}  // namespace

std::unique_ptr<Panel> MakeRecordPanel(Services& services, std::shared_ptr<AppRecording> recording, std::shared_ptr<audio::Sessions> sessions,
                                       ReplayOutside outside) {
    return std::make_unique<RecordPanel>(services, std::move(recording), std::move(sessions), std::move(outside));
}

}  // namespace mixbar
