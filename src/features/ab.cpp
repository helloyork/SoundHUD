#include "features/ab.h"

#include <algorithm>

#include "core/log.h"
#include "core/tr.h"
#include "features/silencer.h"

namespace soundhud {

std::shared_ptr<void> AbStatus::Watch(std::function<void()> changed) {
    auto watcher = std::make_shared<std::function<void()>>(std::move(changed));
    watchers_.push_back(watcher);
    return watcher;
}

void AbStatus::Set(const AbGroups& groups, std::optional<AbGroup> active, AbGroup next) {
    if (groups == groups_ && active == active_ && next == next_) return;
    groups_ = groups;
    active_ = active;
    next_ = next;
    std::erase_if(watchers_, [](const auto& w) { return w.expired(); });
    const auto all = watchers_;  // a call may add one
    for (const auto& weak : all)
        if (const auto watcher = weak.lock()) (*watcher)();
}

namespace {

constexpr wchar_t kSilent = 0xE992;  // Volume0 in Segoe Fluent Icons

// "Music +2": under a sector there is room for one name.
std::wstring Who(const std::vector<AbApp>& apps) {
    if (apps.empty()) return {};
    return apps.front().name + (apps.size() > 1 ? L" +" + std::to_wstring(apps.size() - 1) : L"");
}

class AbSector : public SectorAction {
public:
    AbSector(Services& services, std::shared_ptr<audio::Sessions> sessions, std::shared_ptr<Silencer> silencer)
        : services_(services), sessions_(std::move(sessions)), silencer_(std::move(silencer)), ab_(*silencer_->Ab()) {}

    wheel::Item Describe(HWND foreground) override {
        wheel::Item item{.on = ab_.Active().has_value(), .iconText = ab_.Active() ? LetterOf(*ab_.Active()) : kAbIcon};
        if (off_ && ab_.Active()) {
            item.label = Tr(Str::TurnOffAb);
        } else if (ab_.Groups().Complete()) {
            item.label = Tr(Str::SwitchToGroup, LetterOf(ab_.Next()));
            item.detail = Who(ab_.Groups().Apps(ab_.Next()));
        } else {
            // Who is in front takes longer to find out than a sector may take to answer (see MuteForeground).
            if (foreground && foreground != window_) LookUp(foreground);
            item.label = Tr(Str::AddToGroup, LetterOf(Missing()));
            if (foreground) item.detail = front_;
        }
        return item;
    }

    void Run(HWND foreground) override {
        const bool off = off_;
        Dismiss();
        if (off && ab_.Active()) ab_.TurnOff(foreground);
        else if (ab_.Groups().Complete()) ab_.SwitchTo(ab_.Next(), foreground);
        else Add(foreground);
    }

    // While A/B is on there are two things to choose from: the other group, and to turn it off.
    bool Scroll(int steps, wheel::Center* center) override {
        if (!ab_.Active()) return false;
        if (steps) {
            if (!direction_) direction_ = steps;
            off_ = (steps > 0) == (direction_ > 0);
            services_.sectorsChanged();
        }
        if (!direction_) return false;
        if (off_) *center = {Tr(Str::TurnedOff), Tr(Str::Ab)};
        else *center = {LetterOf(ab_.Next()), Who(ab_.Groups().Apps(ab_.Next()))};
        return true;
    }

    // The wheel has closed: whoever is in front the next time is asked about then.
    void Dismiss() override {
        ++question_;
        window_ = nullptr;
        front_.clear();
        off_ = false;
        direction_ = 0;
    }

private:
    AbGroup Missing() const { return ab_.Groups().Apps(AbGroup::A).empty() ? AbGroup::A : AbGroup::B; }

    template <typename F>
    void AskWhoIsInFront(HWND window, F answer) {
        sessions_->Read(window, [alive = std::weak_ptr<int>(alive_), answer = std::move(answer)](const audio::Listing& l) {
            if (!alive.expired()) answer(l);
        });
    }

    void LookUp(HWND window) {
        ++question_;
        window_ = window;
        front_.clear();
        AskWhoIsInFront(window, [this, question = question_](const audio::Listing& l) {
            if (question != question_) return;
            front_ = l.front.name;
            if (!front_.empty()) services_.sectorsChanged();
        });
    }

    void Add(HWND window) {
        AskWhoIsInFront(window, [this, window](const audio::Listing& l) {
            const auto say = [&](const std::wstring& title, const std::wstring& text, const std::wstring& path, bool done = false) {
                services_.notices.Show({.title = title,
                                        .text = text,
                                        .iconPath = path,
                                        .glyph = done ? wchar_t{} : kSilent,
                                        .tone = done ? ui::Notice::Tone::Plain : ui::Notice::Tone::Quiet,
                                        .window = window,
                                        .iconText = done ? LetterOf(Missing()) : L""});
            };
            if (!l.front) {
                Log(L"ab: no program in front (%ls)", DescribeWindow(window).c_str());
                return say(Tr(Str::NoAppInFront), {}, {});
            }
            // By the name under which it is listed: the sound may come from a helper of the window's program.
            const std::vector<size_t> which = audio::SessionsOf(l.front, l.sessions);
            const auto program = std::find_if(l.programs.begin(), l.programs.end(), [&](const audio::Program& p) {
                return !which.empty() && p.key == l.sessions[which.front()].program;
            });
            if (program == l.programs.end() || !CanBeInAGroup(AppOf(*program))) return say(l.front.name, Tr(Str::NotUsingAudio), l.front.path);
            if (ab_.Groups().Complete()) return;  // another way was quicker
            if (const std::optional<AbGroup> in = ab_.Groups().Of(program->key))
                return say(program->name, Tr(Str::AlreadyInGroup, LetterOf(*in)), program->path);
            const std::wstring text = Tr(Str::AddedToGroup, LetterOf(Missing()));
            say(program->name, text, program->path, true);
            ab_.Put(AppOf(*program), Missing());
        });
    }

    Services& services_;
    const std::shared_ptr<audio::Sessions> sessions_;
    const std::shared_ptr<Silencer> silencer_;
    AbStatus& ab_;
    std::shared_ptr<int> alive_ = std::make_shared<int>();
    // For the opening of the wheel that is going on: the window asked about, and who is behind it.
    HWND window_ = nullptr;
    std::wstring front_;
    int question_ = 0;
    // What the notches have picked: to turn it off, and the way in which that lies. 0 as long as nobody has turned the
    // mouse wheel.
    bool off_ = false;
    int direction_ = 0;
};

}  // namespace

std::shared_ptr<AbStatus> RegisterAb(Services& services, Actions& actions, std::shared_ptr<audio::Sessions> sessions,
                                     std::shared_ptr<Silencer> silencer) {
    const std::shared_ptr<AbStatus> status = silencer->Ab();
    actions.Add(L"ab", std::make_unique<AbSector>(services, std::move(sessions), std::move(silencer)));
    return status;
}

}  // namespace soundhud
