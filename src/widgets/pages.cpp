#include "widgets/pages.h"

#include <algorithm>
#include <utility>

#include "core/tr.h"

namespace soundhud::widgets {

namespace {

using namespace ui;

constexpr std::pair<Page, Str> kPages[] = {
    {Page::Style, Str::Style}, {Page::Color, Str::Color}, {Page::Background, Str::Background}, {Page::Behavior, Str::Behavior}};
constexpr float kBetweenLines = 6;

}  // namespace

// All of them in the same place.
class Pages::Body : public View {
protected:
    Size OnMeasure(Size available) override {
        // What is on a page, and not the page: that is hidden, but for one, and takes no room.
        float highest = 0;
        for (const auto& page : Children()) highest = std::max(highest, static_cast<ScrollView&>(*page).Content().Measure({available.w, kUnbounded}).h);
        return {available.w, std::min(highest, available.h)};
    }
};

Pages::Pages() {
    names_ = &Add<Segmented>();
    names_->SetMargin({kSide, 0, kSide, 10});
    names_->onSelect = [this](int i) {
        Show(there_[static_cast<size_t>(i)]);
        Call(onShow, shown_);
    };
    auto& body = Add<Body>();
    body.SetGrow(1);
    for (ScrollView*& page : pages_) {
        page = &body.Add<ScrollView>();
        page->Content().SetGap(kBetweenLines);
        page->Content().SetPadding({kSide, 0, kSide, 0});
    }
    Fill();
}

void Pages::Clear() {
    for (ScrollView* page : pages_) page->Content().RemoveAll();
}

void Pages::Fill() {
    there_.clear();
    std::vector<Choice> names;
    for (const auto& [page, name] : kPages) {
        if (!Has(page)) continue;
        there_.push_back(page);
        names.push_back({Tr(name)});
    }
    names_->SetChoices(std::move(names));
    names_->SetVisible(there_.size() > 1);
    Show(wanted_);
}

void Pages::Show(Page page) {
    wanted_ = page;
    const auto at = std::ranges::find(there_, page);
    const size_t index = at == there_.end() ? 0 : static_cast<size_t>(at - there_.begin());
    shown_ = there_.empty() ? page : there_[index];
    names_->SetSelected(static_cast<int>(index));
    for (size_t i = 0; i < pages_.size(); ++i) pages_[i]->SetVisible(i == static_cast<size_t>(shown_));
}

}  // namespace soundhud::widgets
