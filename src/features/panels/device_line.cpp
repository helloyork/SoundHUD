#include "features/panels/device_line.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "core/tr.h"
#include "core/ui_thread.h"

namespace soundhud {

using audio::DeviceSettings;
using audio::SampleFormat;

std::wstring FormatWords(const SampleFormat& format) {
    std::wstring rate = std::to_wstring(format.rate / 1000);
    if (const unsigned rest = format.rate % 1000) {
        std::wstring digits = std::to_wstring(1000 + rest).substr(1);  // 050 of 22050
        digits.erase(digits.find_last_not_of(L'0') + 1);
        rate += L"." + digits;
    }
    return Tr(Str::SampleFormatWords, rate, format.bits);
}

FormatMenu MenuOf(std::vector<SampleFormat> offered, const SampleFormat& now) {
    FormatMenu menu{std::move(offered)};
    std::vector<SampleFormat>& all = menu.formats;
    if (now.rate && std::find(all.begin(), all.end(), now) == all.end()) all.push_back(now);
    std::sort(all.begin(), all.end());
    const auto at = std::find(all.begin(), all.end(), now);
    if (at != all.end()) menu.selected = static_cast<int>(at - all.begin());
    return menu;
}

// What has been asked of one device and is not over. One thing goes to Windows at a time, and of several formats chosen
// meanwhile only the last. It goes on when the line is gone, so that what was chosen last is what it comes to.
struct DeviceLine::Changes : std::enable_shared_from_this<DeviceLine::Changes> {
    std::shared_ptr<audio::DeviceFormats> formats;
    ui::Notices* notices = nullptr;
    HWND window = nullptr;
    std::wstring id, name;
    wchar_t glyph = 0;
    std::optional<SampleFormat> format;  // these are what the line shows
    std::optional<bool> exclusive;
    std::function<void(const DeviceSettings& now)> over;  // after each change

    void Choose(const SampleFormat& f) {
        format = f;
        formatWaits_ = true;
        Next();
    }
    void Allow(bool allowed) {
        exclusive = allowed;
        exclusiveWaits_ = true;
        Next();
    }

private:
    void Next() {
        if (busy_) return;
        if (std::exchange(formatWaits_, false)) {
            Send([f = *format](Changes& c, DeviceSettings* now) { return c.formats->SetFormat(c.id, f, now); },
                 [](Changes& c, bool ok) {
                     if (c.formatWaits_) return;
                     c.format.reset();
                     if (!ok) c.Say({c.name, Tr(Str::CouldNotChangeFormat), L"", c.glyph});
                 });
        } else if (std::exchange(exclusiveWaits_, false)) {
            Send([allowed = *exclusive](Changes& c, DeviceSettings* now) { return c.formats->SetExclusive(c.id, allowed, now); },
                 [](Changes& c, bool ok) {
                     if (c.exclusiveWaits_) return;
                     c.exclusive.reset();
                     if (!ok) c.Say({Tr(Str::ExclusiveMode), Tr(Str::CouldNotChange), L"", c.glyph});
                 });
        }
    }
    void Send(std::function<bool(Changes&, DeviceSettings*)> change, std::function<void(Changes&, bool ok)> done) {
        busy_ = true;
        formats->Run([self = shared_from_this(), change = std::move(change), done = std::move(done)] {
            DeviceSettings now;
            const bool ok = change(*self, &now);
            ui_thread::Post([self, done, ok, now] {
                self->busy_ = false;
                done(*self, ok);
                if (const auto tell = self->over) tell(now);
                self->Next();
            });
        });
    }
    void Say(ui::Notice notice) {
        notice.tone = ui::Notice::Tone::Quiet;
        notice.window = window;
        notices->Show(notice);
    }

    bool busy_ = false, formatWaits_ = false, exclusiveWaits_ = false;
};

namespace {
constexpr float kLineHeight = 32, kBetween = 12;
}

DeviceLine::DeviceLine(Services& services, std::shared_ptr<audio::DeviceFormats> formats)
    : services_(services), formats_(std::move(formats)) {
    format_ = &Add<ui::DropDown>();
    format_->SetCompact(true);
    format_->onOpening = [this] { return LookUp(); };
    format_->onSelect = [this](int i) {
        if (changes_ && i >= 0 && i < static_cast<int>(shown_.size())) {
            changes_->window = services_.shell.Foreground();
            changes_->Choose(shown_[i]);
        }
    };
    exclusiveRow_ = &Add<ui::Row>(10.0f);
    auto& words = exclusiveRow_->Add<ui::Label>(Tr(Str::ExclusiveMode));
    words.SetColor(ui::theme::kTextDim);
    words.SetGrow(1);
    exclusive_ = &exclusiveRow_->Add<ui::Toggle>();
    exclusive_->onChange = [this](bool on) {
        if (!changes_) return;
        changes_->window = services_.shell.Foreground();
        changes_->Allow(on);
    };
    SetVisible(false);
}

DeviceLine::~DeviceLine() {
    if (changes_) changes_->over = {};
}

void DeviceLine::Follow(const audio::OutputDevice* device, const audio::OutputList& all) {
    const std::wstring id = device ? device->id : L"";
    if (id != id_) {
        // What the line says of the one before stays until the new one has been read, a moment later, but it can do no more.
        id_ = id;
        watch_.reset();
        if (changes_) changes_->over = {};
        changes_.reset();
        offered_.clear();
        asked_ = answered_ = false;
        format_->SetChoices({});
        alive_ = std::make_shared<int>(0);
        if (device) {
            changes_ = std::make_shared<Changes>();
            changes_->formats = formats_;
            changes_->notices = &services_.notices;
            changes_->id = id;
            changes_->over = [this](const DeviceSettings& now) {
                if (now.format.rate) settings_ = now;
                Show();
            };
            watch_ = formats_->Watch(id, [this](const DeviceSettings& now) {
                settings_ = now;
                known_ = true;
                Show();
            });
        } else {
            known_ = false;
        }
    }
    if (device) {
        changes_->name = audio::OutputName(*device, all);
        changes_->glyph = audio::Glyph(device->form);
        format_->SetTip(audio::FullName(*device));
    }
    Show();
}

void DeviceLine::Show() {
    SetVisible(known_);
    if (!known_) return;
    const SampleFormat now = changes_ && changes_->format ? *changes_->format : settings_.format;
    FormatMenu menu = MenuOf(offered_, now);
    std::vector<ui::Choice> choices;
    for (const SampleFormat& f : menu.formats) choices.push_back({FormatWords(f)});
    shown_ = std::move(menu.formats);
    format_->SetChoices(std::move(choices));
    format_->SetSelected(menu.selected);
    format_->SetVisible(now.rate != 0);
    exclusive_->SetOn(changes_ && changes_->exclusive ? *changes_->exclusive : settings_.exclusive);
}

// Before the list opens. The device is asked once, and the list opens when it has answered, unless the pointer has left.
bool DeviceLine::LookUp() {
    if (answered_) return true;
    if (!changes_ || std::exchange(asked_, true)) return false;
    formats_->Run([this, formats = formats_, id = id_, alive = std::weak_ptr<int>(alive_)] {
        std::vector<SampleFormat> offered = formats->Offered(id);
        ui_thread::Post([this, alive, offered = std::move(offered)]() mutable {
            if (alive.expired()) return;
            offered_ = std::move(offered);
            answered_ = true;
            Show();
            if (format_->Hovered()) format_->Open();
        });
    });
    return false;
}

bool DeviceLine::Beside(float width) {
    return format_->Measure({ui::kUnbounded, kLineHeight}).w + kBetween + exclusiveRow_->Measure({ui::kUnbounded, kLineHeight}).w <= width;
}

ui::Size DeviceLine::OnMeasure(ui::Size available) {
    const bool both = format_->Visible();
    return {available.w, both && !Beside(available.w) ? 2 * kLineHeight : kLineHeight};
}

void DeviceLine::OnLayout() {
    const float w = Bounds().w, h = 28;
    const ui::Size format = format_->Measure({w, h});
    const bool beside = !format_->Visible() || Beside(w);
    format_->Arrange({0, (kLineHeight - h) / 2, format.w, h});
    const ui::Size exclusive = exclusiveRow_->Measure({ui::kUnbounded, kLineHeight});
    if (beside) exclusiveRow_->Arrange({w - exclusive.w, 0, exclusive.w, kLineHeight});
    else exclusiveRow_->Arrange({0, kLineHeight, w, kLineHeight});
}

}  // namespace soundhud
