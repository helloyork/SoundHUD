#include "features/panels/output_panel.h"

#include <algorithm>

#include "core/tr.h"
#include "features/panels/device_line.h"
#include "ui/controls.h"
#include "ui/layout.h"
#include "ui/scroll.h"

namespace soundhud {

namespace {

using namespace ui;

constexpr wchar_t kSpeakers = 0xE7F5, kLeaveOut = 0xF140, kPhone = 0xE717;

constexpr float kTileWidth = 150, kTileHeight = 92;  // at least this wide

// An icon with a tip on something that is pressed as a whole: a press on it is a press on that.
class Badge : public Pressable {
public:
    explicit Badge(wchar_t glyph) {
        SetSize(24, 24);
        icon_ = &Add<Icon>(glyph, 16.0f);
    }
    void SetColor(Color color) { icon_->SetColor(color); }

protected:
    void OnLayout() override { icon_->Arrange({4, 4, 16, 16}); }

private:
    Icon* icon_;
};

class DeviceTile : public Tile {
public:
    DeviceTile() {
        auto& all = Add<Column>();
        all.SetPadding({kPad, kPad, kPad, kPad - 2});
        auto& top = all.Add<Row>(4.0f);
        glyph_ = &top.Add<Icon>(wchar_t(0), 24.0f);
        calls_ = &top.Add<Badge>(kPhone);
        calls_->SetTip(Tr(Str::DefaultForCommunications));
        calls_->onClick = [this] { Call(onClick); };
        all.Add<View>().SetGrow(1);
        name_ = &all.Add<Label>(L"", TextStyle::Strong);
        kind_ = &all.Add<Label>(L"", TextStyle::Caption);
        kind_->SetHeight(LineHeight(TextStyle::Caption));  // also without a text: the names are all at one height
        skip_ = &Add<IconButton>(kLeaveOut);
        skip_->onClick = [this] { Call(onSkip, !skipped_); };
    }
    std::function<void(bool skipped)> onSkip;

    void Bind(const audio::OutputDevice& d, const audio::OutputLabel& label, bool current, bool calls, bool skipped) {
        full_ = audio::FullName(d);
        skipped_ = skipped;
        glyph_->SetGlyph(audio::Glyph(d.form));
        name_->SetText(label.name);
        kind_->SetText(label.kind);
        calls_->SetVisible(calls);
        skip_->SetTip(Tr(skipped ? Str::IncludeInWheelSwitching : Str::ExcludeFromWheelSwitching));
        SetMark(current ? Mark::Chosen : Mark::None);
        SetFaint(skipped);
        OnLook();
        ShowButton();
    }

protected:
    void OnLayout() override {
        Tile::OnLayout();
        constexpr float kButton = 28, kEdge = 8;
        skip_->Arrange({Bounds().w - kEdge - kButton, kEdge, kButton, kButton});
    }
    void OnHoverChanged() override {
        Tile::OnHoverChanged();
        ShowButton();
        if (Hovered()) SetTip(name_->Trimmed() || kind_->Trimmed() ? full_ : L"");
    }
    void OnLook() override {
        glyph_->SetColor(Ink());
        name_->SetColor(Ink());
        kind_->SetColor(InkDim());
        calls_->SetColor(InkDim());
        skip_->SetInk(GetMark() == Mark::Chosen ? Ink() : theme::kText);
    }

private:
    static constexpr float kPad = 12;

    // A device that is left out always says so; for the others it is something that can be done.
    void ShowButton() { skip_->SetVisible(skipped_ || Hovered()); }

    std::wstring full_;
    bool skipped_ = false;
    Icon* glyph_;
    Badge* calls_;
    Label* name_;
    Label* kind_;
    IconButton* skip_;
};

class OutputPanel : public Panel {
public:
    OutputPanel(Services& services, std::shared_ptr<Outputs> outputs, std::shared_ptr<audio::DeviceFormats> formats)
        : Panel(services, {.id = L"output",
                           .title = Str::OutputDevices,
                           .railName = Str::RailOutputDevices,
                           .glyph = kSpeakers,
                           .intent = Intent::Control,
                           .size = {344, 290},   // four devices, and the line below them
                           .least = {200, 234},  // one, the edge of the next, and the line in two parts
                           .openAtFirst = true,
                           .onRail = true}),
          outputs_(std::move(outputs)),
          formats_(std::move(formats)) {}

    std::unique_ptr<View> CreateView() override {
        auto content = std::make_unique<Column>();
        tiles_ = &content->Add<TileList>(kTileWidth, kTileHeight);
        tiles_->SetGrow(1);
        tiles_->Content().SetPadding({theme::kPadding, 0, theme::kPadding, 7});  // with more, four devices would scroll by a hair
        nothing_ = &content->Add<Placeholder>(Tr(Str::NoOutputDevices));
        nothing_->SetGrow(1);
        line_ = &content->Add<DeviceLine>(services_, formats_);
        line_->SetMargin({theme::kPadding, 6, theme::kPadding, 12});

        alive_ = std::make_shared<int>(0);
        watch_ = outputs_->Watch([this](const audio::OutputList& devices) {
            devices_ = devices;
            known_ = true;
            Refresh();
        });
        return content;
    }

    void DestroyView() override {
        watch_.reset();
        alive_.reset();
        switching_.clear();
        tiles_ = nullptr;
        nothing_ = nullptr;
        line_ = nullptr;
    }

    void Refresh() override {
        if (!tiles_) return;
        tiles_->SetVisible(!devices_.empty());
        nothing_->SetVisible(devices_.empty() && known_);  // until then, nothing is better than a guess
        const auto is = [&](const std::wstring& id) {
            return std::any_of(devices_.begin(), devices_.end(), [&](const audio::OutputDevice& d) { return d.id == id; });
        };
        const bool switching = is(switching_);
        const std::vector<std::wstring> skipped = outputs_->Skipped();
        tiles_->Sync<DeviceTile>(
            devices_, [](const audio::OutputDevice& d) { return d.id; },
            [&](DeviceTile& tile, const audio::OutputDevice& d) {
                const bool skip = std::find(skipped.begin(), skipped.end(), d.id) != skipped.end();
                const bool calls = !switching && !d.IsDefault() && (d.roles & audio::kCommunications) != 0;
                tile.Bind(d, audio::LabelOutput(d, devices_), switching ? d.id == switching_ : d.IsDefault(), calls, skip);
                tile.onClick = [this, d] { Choose(d); };
                tile.onSkip = [this, id = d.id](bool skipIt) {
                    outputs_->SetSkipped(id, skipIt);
                    Refresh();
                };
            });
        const auto current = std::find_if(devices_.begin(), devices_.end(), [&](const audio::OutputDevice& d) {
            return switching ? d.id == switching_ : d.IsDefault();
        });
        line_->Follow(current == devices_.end() ? nullptr : &*current, devices_);
    }

private:
    // It is marked at once, and stays so unless nothing comes of it.
    void Choose(const audio::OutputDevice& device) {
        OutputChoice choice;
        choice.Pick(device);
        switching_ = device.id;
        outputs_->Switch(std::move(choice), services_.shell.Foreground(),
                         [this, id = device.id, turn = ++switches_, alive = std::weak_ptr<int>(alive_)](unsigned roles) {
                             if (alive.expired() || turn != switches_) return;
                             switching_.clear();
                             // The watch will say the same in a moment; until then the mark must not jump back.
                             for (audio::OutputDevice& d : devices_) d.roles = d.id == id ? d.roles | roles : d.roles & ~roles;
                             Refresh();
                         });
        Refresh();
    }

    const std::shared_ptr<Outputs> outputs_;
    const std::shared_ptr<audio::DeviceFormats> formats_;

    // What was last known stays from one view to the next, and is corrected a moment after it is shown.
    audio::OutputList devices_;
    bool known_ = false;
    int switches_ = 0;

    // Only with a view.
    std::wstring switching_;  // the device that was clicked last, until that is done
    TileList* tiles_ = nullptr;
    Placeholder* nothing_ = nullptr;
    DeviceLine* line_ = nullptr;
    std::shared_ptr<int> alive_;
    std::shared_ptr<void> watch_;
};

}  // namespace

std::unique_ptr<Panel> MakeOutputPanel(Services& services, std::shared_ptr<Outputs> outputs,
                                       std::shared_ptr<audio::DeviceFormats> formats) {
    return std::make_unique<OutputPanel>(services, std::move(outputs), std::move(formats));
}

}  // namespace soundhud
