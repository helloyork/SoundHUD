#include "widgets/card_settings.h"

#include <iterator>
#include <string>

#include "ui/controls.h"
#include "ui/theme.h"
#include "widgets/inks.h"
#include "widgets/setting_lines.h"

namespace soundhud::widgets {

void CardSettings::Set(std::vector<std::pair<const wchar_t*, json::Value>> values, bool done) {
    for (auto& [key, value] : values) all_.Set(key, std::move(value));
    for (const auto& show : followers_) show(all_);
    changed_(all_, done);
}

void CardSettings::Follow(std::function<void(const json::Value&)> show) {
    show(all_);
    followers_.push_back(std::move(show));
}

namespace {

// A way to draw it, shown by drawing it.
class StyleTile : public ui::Tile {
public:
    explicit StyleTile(std::unique_ptr<Miniature> picture) : picture_(picture.get()) { Insert(0, std::move(picture)); }
    void Show(const json::Value& settings, bool selected) {
        SetMark(selected ? Mark::Selected : Mark::None);
        picture_->Show(settings, Backing::Dark);
    }

protected:
    void OnLayout() override { picture_->Arrange(LocalBounds().Inset(9)); }

private:
    Miniature* const picture_;
};

}  // namespace

void AddStyles(ui::Column& to, const WidgetType& type, const std::shared_ptr<CardSettings>& now, const std::vector<Style>& styles,
               std::function<void(json::Value*)> plain) {
    constexpr size_t kInARow = 4;
    auto& rows = to.Add<ui::Column>(ui::theme::kGap);
    rows.SetMargin({0, 0, 0, 4});
    ui::Row* row = nullptr;
    for (size_t i = 0; i < styles.size(); ++i) {
        const Style& style = styles[i];
        if (i % kInARow == 0) row = &rows.Add<ui::Row>(ui::theme::kGap);
        auto& tile = row->Add<StyleTile>(type.CreateMiniature());
        tile.SetHeight(48);
        tile.SetGrow(1);
        tile.SetTip(Tr(style.name));
        now->Follow([&tile, plain, id = style.id](const json::Value& all) {
            json::Value its = all;
            const bool chosen = all[L"style"].AsString() == id;
            its.Set(L"style", id);
            if (plain) plain(&its);
            tile.Show(its, chosen);
        });
        tile.onClick = [now, id = style.id] { now->Set(L"style", id); };
    }
    // Those in the last of several rows are as wide as the ones above them.
    for (size_t i = styles.size(); i > kInARow && i % kInARow; ++i) row->Add<ui::Spacer>();
}

// The same colours under each other, so that the two of a gradient are in sight together.
void AddInkLines(ui::Column& to, const std::shared_ptr<CardSettings>& now) {
    const Inks chosen = LoadInks(now->All());
    std::vector<Ink> inks;
    size_t ink = 0, into = std::size(kSpots);
    for (const Spot spot : kSpots) {
        if (spot == chosen.ink) ink = inks.size();
        if (spot == chosen.into) into = inks.size();
        inks.push_back({ColorOf(spot), Tr(NameOf(spot))});
    }
    AddInks(to, Tr(Str::Color), inks, ink, [now](size_t i) { now->Set(L"colour", IdOf(kSpots[i])); });
    inks.push_back({.name = Tr(Str::NoGradient), .none = true});
    AddInks(to, Tr(Str::Gradient), inks, into, [now](size_t i) { now->Set(L"gradient", i < std::size(kSpots) ? IdOf(kSpots[i]) : L"none"); });
}

}  // namespace soundhud::widgets
