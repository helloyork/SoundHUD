#include "features/panels/settings_panel.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/gpu.h"
#include "core/log.h"
#include "core/tr.h"
#include "features/panels/replay_panel.h"
#include "features/panels/time_words.h"
#include "features/panels/wheel_panel.h"
#include "overlay/blur.h"
#include "ui/controls.h"
#include "ui/key_picker.h"
#include "ui/layout.h"
#include "ui/scroll.h"

namespace soundhud {

namespace {

using namespace ui;
using overlay::Background;
using theme::Look;

constexpr wchar_t kGear = 0xE713;  // Settings

constexpr Str kNames[] = {Str::Wheel, Str::PanelLook, Str::OverlayBackground, Str::ReplayBufferLength, Str::PushToTalk, Str::LanguageBoth};

// The choices of the language, in the order of LanguageChoice.
constexpr LanguageChoice kLanguages[] = {LanguageChoice::Auto, LanguageChoice::English, LanguageChoice::Chinese};

// The names line up: as wide as the longest of them.
float NameWidth() {
    float widest = 0;
    for (const Str name : kNames) {
        Label label(Tr(name));
        widest = std::max(widest, std::ceil(label.Measure({kUnbounded, kUnbounded}).w));
    }
    return widest;
}

// A line: the name on the left, in grey, and what is chosen on the right.
template <class Choosing, class... Args>
Choosing& AddLine(Column& lines, Str text, float names, Args&&... args) {
    auto& line = lines.Add<Row>(12.0f);
    line.SetHeight(theme::kControlHeight);
    auto& name = line.Add<Label>(Tr(text));
    name.SetColor(theme::kTextDim);
    name.SetWidth(names);
    line.Add<Spacer>();
    return line.Add<Choosing>(std::forward<Args>(args)...);
}

// Asks DXGI, and says in the log what it found. A few milliseconds, once for each time a blur is chosen.
bool AskDxgi() {
    LARGE_INTEGER from, to, frequency;
    QueryPerformanceCounter(&from);
    const std::vector<gpu::Adapter> adapters = gpu::ListAdapters();
    QueryPerformanceCounter(&to);
    QueryPerformanceFrequency(&frequency);
    std::wstring list;
    for (const gpu::Adapter& a : adapters) list += (list.empty() ? L"" : L"; ") + gpu::Describe(a);
    const bool discrete = gpu::HasDiscrete(adapters);
    Log(L"gpu: %ls; %ls a discrete one (%.1f ms)", list.empty() ? L"DXGI lists nothing" : list.c_str(), discrete ? L"there is" : L"there is not",
        (to.QuadPart - from.QuadPart) * 1000.0 / frequency.QuadPart);
    return discrete;
}

class SettingsPanel : public Panel {
public:
    SettingsPanel(Services& services, overlay::BackgroundChoice& background, std::shared_ptr<Replay> replay,
                  std::shared_ptr<Microphone> microphone, SettingsOutside outside)
        : Panel(services, {.id = kSettingsPanel,
                           .title = Str::Settings,
                           .glyph = kGear,
                           .intent = Intent::Settings,
                           .size = {380, 287},     // the six lines
                           .least = {330, 287}}),  // and the question whole, with its line wrapped, in either language
          background_(background),
          replay_(std::move(replay)),
          microphone_(std::move(microphone)),
          outside_(std::move(outside)) {
        if (!outside_.hasDiscreteGpu) outside_.hasDiscreteGpu = AskDxgi;
        if (!outside_.displayLanguage) outside_.displayLanguage = DisplayLanguage;
        if (!outside_.transparency) outside_.transparency = [] { return overlay::WindowsTransparency().Now(); };
        background_.Set(overlay::ReadBackground(services.settings.Root()));
        background_.SetLook(overlay::ReadLook(services.settings.Root()));
    }

    std::unique_ptr<View> CreateView() override {
        auto scroll = std::make_unique<ScrollView>();
        Column& lines = scroll->Content();
        lines.SetPadding({theme::kPadding, 0, theme::kPadding, theme::kPadding});
        lines.SetGap(theme::kGap);
        const float names = NameWidth();

        AddLine<Button>(lines, Str::Wheel, names, Tr(Str::EditWheel)).onClick = [this] { services_.shell.ShowPanel(kWheelPanel); };

        look_ = &AddLine<Segmented>(lines, Str::PanelLook, names);
        look_->SetChoices({{Tr(Str::LookLayers)}, {Tr(Str::LookGlass)}, {Tr(Str::LookTinted)}});
        look_->onSelect = [this](int selected) { Choose({background_.Get(), theme::kLooks[std::clamp(selected, 0, 2)]}); };
        aboutLook_ = &AddQuestion(lines);
        solid_ = &AddNote(lines, Str::NoTransparencySolid);

        choice_ = &AddLine<Segmented>(lines, Str::OverlayBackground, names);
        choice_->SetChoices({{Tr(Str::Dim)}, {Tr(Str::Blur)}});
        choice_->onSelect = [this](int selected) { Choose({selected == 1 ? Background::Blur : Background::Dim, background_.Look()}); };
        aboutBackground_ = &AddQuestion(lines);
        dimmed_ = &AddNote(lines, Str::NoTransparencyDimmed);

        length_ = &AddLine<DropDown>(lines, Str::ReplayBufferLength, names);
        length_->onSelect = [this](int selected) { ChooseLength(lengths_[static_cast<size_t>(selected)]); };
        lengths_.clear();

        key_ = &AddLine<KeyPicker>(lines, Str::PushToTalk, names);
        key_->pick = [this](auto answer) { return services_.keys.Pick(std::move(answer)); };
        key_->accepts = PushToTalk::CanBe;
        key_->onChange = [this](uint32_t key) { microphone_->SetTalkKey(key); };

        // English and 中文 in their own words, whatever the language of the moment: that is how they are found.
        language_ = &AddLine<DropDown>(lines, Str::LanguageBoth, names);
        language_->SetChoices({{Tr(Str::Auto)}, {TrIn(Language::English, Str::English)}, {TrIn(Language::Chinese, Str::Chinese)}});
        language_->onSelect = [this](int selected) { ChooseLanguage(kLanguages[std::clamp(selected, 0, 2)]); };
        return scroll;
    }

    void DestroyView() override {
        // A question that was not answered was not asked: the next time, the line shows what is chosen.
        asked_.reset();
        look_ = choice_ = nullptr;
        aboutLook_ = aboutBackground_ = nullptr;
        solid_ = dimmed_ = nullptr;
        length_ = nullptr;
        key_ = nullptr;
        language_ = nullptr;
    }

    void Refresh() override {
        if (!choice_) return;
        // While it asks, the line says what was pressed, and the other one what there is.
        const Look look = background_.Look();
        const bool aboutLook = asked_ && asked_->look != look, aboutBackground = asked_ && !aboutLook;
        look_->SetSelected(static_cast<int>(std::ranges::find(theme::kLooks, asked_ ? asked_->look : look) - std::begin(theme::kLooks)));
        aboutLook_->SetVisible(aboutLook);
        choice_->SetSelected((aboutBackground ? asked_->background : background_.Behind()) == Background::Blur ? 1 : 0);
        choice_->Parent()->SetEnabled(look != Look::Glass);
        aboutBackground_->SetVisible(aboutBackground);
        const overlay::Transparency there = background_.Behind() == Background::Blur ? outside_.transparency() : overlay::Transparency::Shown;
        const bool nothingBlurred = there != overlay::Transparency::Shown, saver = there == overlay::Transparency::EnergySaver;
        solid_->SetText(Tr(saver ? Str::EnergySaverSolid : Str::NoTransparencySolid));
        solid_->SetVisible(nothingBlurred && look == Look::Glass);
        dimmed_->SetText(Tr(saver ? Str::EnergySaverDimmed : Str::NoTransparencyDimmed));
        dimmed_->SetVisible(nothingBlurred && look != Look::Glass);
        ShowLength();
        key_->SetKey(microphone_->TalkKey());
        const LanguageChoice language = ReadLanguageChoice(services_.settings.Root());
        language_->SetSelected(static_cast<int>(std::ranges::find(kLanguages, language) - std::begin(kLanguages)));
    }

private:
    // What is behind the panels depends on both, so they are chosen together.
    struct Pair {
        Background background;
        Look look;
    };

    // What there is to know about a line, under it.
    static Label& AddNote(Column& to, Str text) {
        auto& note = to.Add<Label>(Tr(text));
        note.SetWrap(true);
        return note;
    }

    // Asked in the line itself, under it, only while it is asked.
    Column& AddQuestion(Column& lines) {
        auto& question = lines.Add<Column>(theme::kGap);
        AddNote(question, Str::NoDiscreteGpu);
        auto& answers = question.Add<Row>(theme::kGap);
        auto& yes = answers.Add<Button>(Tr(Str::UseBlur), Button::Kind::Main);
        yes.SetGrow(1);
        yes.onClick = [this] {
            if (asked_) Take(*asked_);
        };
        auto& no = answers.Add<Button>(Tr(Str::Cancel));
        no.SetHeight(theme::kMainHeight);  // beside the other, as high as it
        no.onClick = [this] {
            asked_.reset();
            Refresh();
        };
        return question;
    }

    // What the buffer keeps, also when settings.json says something none of the choices is: that is one of them then.
    void ShowLength() {
        const int now = static_cast<int>(std::lround(ReplaySeconds(services_.settings)));
        if (std::vector<int> lengths = ReplayLengths(now); lengths != lengths_) {
            lengths_ = std::move(lengths);
            std::vector<Choice> choices;
            for (int s : lengths_) choices.push_back({LastedSoFar(s * 1000.0)});
            length_->SetChoices(std::move(choices));
        }
        length_->SetSelected(static_cast<int>(std::ranges::find(lengths_, now) - lengths_.begin()));
    }

    void ChooseLength(int seconds) {
        if (seconds != static_cast<int>(std::lround(ReplaySeconds(services_.settings)))) {
            SetReplayLength(services_.settings, *replay_, seconds);
            Log(L"settings: the replay buffer keeps %d s", seconds);
        }
        Refresh();
    }

    // Kept in settings.json, and spoken at once: everything that can be seen is told to say it again. That includes this
    // panel, whose view is made anew; nothing of the old one is touched after that.
    void ChooseLanguage(LanguageChoice choice) {
        if (choice == ReadLanguageChoice(services_.settings.Root())) return Refresh();
        services_.settings.Set(L"language", LanguageChoiceText(choice));
        services_.settings.SaveSoon();
        const Language now = Resolve(choice, outside_.displayLanguage());
        Log(L"settings: the language is %ls, which is %ls here", LanguageChoiceText(choice), now == Language::Chinese ? L"Chinese" : L"English");
        if (now == CurrentLanguage()) return Refresh();
        SetLanguage(now);
        if (services_.languageChanged) services_.languageChanged();
        else Refresh();
    }

    void Choose(const Pair& pair) {
        asked_.reset();
        // DXGI is asked only about a background that needs the GPU, and not when there is one like that already.
        const Background behind = overlay::Behind(pair.background, pair.look);
        if (behind != background_.Behind() && overlay::LookOf(behind).busiesGpu && overlay::AskBeforeChoosing(behind, outside_.hasDiscreteGpu())) {
            asked_ = pair;
            return Refresh();
        }
        Take(pair);
    }

    void Take(Pair pair) {
        asked_.reset();
        if (pair.background != background_.Get()) {
            background_.Set(pair.background);
            overlay::WriteBackground(services_.settings.Section(L"overlay"), pair.background);
            services_.settings.SaveSoon();
            Log(L"settings: the overlay's background is %ls", overlay::NameOf(pair.background));
        }
        if (pair.look != background_.Look()) {
            background_.SetLook(pair.look);
            overlay::WriteLook(services_.settings.Section(L"overlay"), pair.look);
            services_.settings.SaveSoon();
            Log(L"settings: the look of the panels is %ls", theme::NameOf(pair.look));
        }
        Refresh();
    }

    overlay::BackgroundChoice& background_;
    const std::shared_ptr<Replay> replay_;
    const std::shared_ptr<Microphone> microphone_;
    SettingsOutside outside_;

    // Only with a view.
    std::optional<Pair> asked_;  // what is taken if a blur may keep the GPU busy
    Segmented *look_ = nullptr, *choice_ = nullptr;
    Column *aboutLook_ = nullptr, *aboutBackground_ = nullptr;
    Label *solid_ = nullptr, *dimmed_ = nullptr;  // why there is no Glass and no Blur to be seen
    DropDown* length_ = nullptr;
    std::vector<int> lengths_;  // what length_ offers, in seconds
    KeyPicker* key_ = nullptr;
    DropDown* language_ = nullptr;
};

}  // namespace

std::unique_ptr<Panel> MakeSettingsPanel(Services& services, overlay::BackgroundChoice& background, std::shared_ptr<Replay> replay,
                                         std::shared_ptr<Microphone> microphone, SettingsOutside outside) {
    return std::make_unique<SettingsPanel>(services, background, std::move(replay), std::move(microphone), std::move(outside));
}

}  // namespace soundhud
