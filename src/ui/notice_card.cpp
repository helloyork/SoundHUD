#include "ui/notice_card.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>

#include "core/log.h"
#include "ui/canvas.h"

namespace soundhud::ui {

namespace {

// Seconds.
constexpr float kIn = 0.14f, kOut = 0.28f;
constexpr float kMinHold = 1.4f, kMaxHold = 2.6f;

// DIPs.
constexpr float kAboveTaskbar = 48;
constexpr float kRise = 12;  // how far below its place it starts
constexpr float kHeight = 48;
constexpr float kMaxWidth = 480;
constexpr float kPaddingLeft = 12, kPaddingRight = 18, kGaps = 12;
constexpr float kGlyphSize = 20, kGlyphMargin = 2;
constexpr float kBetween = 10;  // the title and the text
constexpr float kLowHeight = 36, kLowWidth = 360;  // of what stays, when it is one thing,
constexpr float kLowMore = 26;                     // and how much higher it is with each other line
constexpr float kLowRoom = kLowHeight + kLowMore * static_cast<float>(kGoings - 1);

}  // namespace

// How wide the title may be where both have this much room: it is cut short first, but not below half of it.
static float TitleWidth(float room, float title, float text) {
    return std::min(title, std::max(room - (text > 0 ? kBetween + text : 0), text > 0 ? room / 2 : room));
}

std::wstring FitNames(const std::wstring& text, const std::vector<std::wstring>& names, const std::function<bool(const std::wstring&)>& fits) {
    if (names.empty() || fits(text)) return text;
    const auto cut = [&](size_t length) {
        std::wstring out = text;
        size_t from = 0;
        for (const std::wstring& name : names) {
            const size_t at = out.find(name, from);
            if (name.empty() || at == std::wstring::npos) continue;
            std::wstring less = name;
            if (length < name.size()) {
                size_t end = length;
                if (end && IS_HIGH_SURROGATE(name[end - 1])) --end;
                while (end && name[end - 1] == L' ') --end;
                less = name.substr(0, end) + L"\x2026";
            }
            out.replace(at, name.size(), less);
            from = at + less.size();
        }
        return out;
    };
    // The most that fits. Not less than a few letters: then the end of it all is cut off as ever.
    size_t least = 4, most = std::ranges::max(names, {}, &std::wstring::size).size();
    while (least < most) {
        const size_t middle = (least + most + 1) / 2;
        if (fits(cut(middle))) least = middle;
        else most = middle - 1;
    }
    return cut(least);
}

NoticeView::NoticeView() : Card(&theme::Surfaces::solid, theme::kRadiusPanel, theme::kNoticeShadow) {
    SetHeight(kHeight);
    SetMaxWidth(kMaxWidth);
    auto& row = Add<Row>(kGaps);
    row.SetPadding({kPaddingLeft, 0, kPaddingRight, 0});
    row.SetGrow(1);
    icon_ = &row.Add<Picture>();
    icon_->SetSize(kPicture, kPicture);
    glyph_ = &row.Add<Icon>(L'\0', kGlyphSize);
    glyph_->SetMargin({kGlyphMargin, 0, 0, 0});  // it is as far from the side as from the top
    words_ = &row.Add<Words>();
    words_->SetGrow(1);
    bar_ = &row.Add<Bar>();
    bar_->SetMargin({4, 0, 0, 0});
    percent_ = &row.Add<Label>(L"", TextStyle::Strong);
    percent_->SetTextAlign(TextAlign::Far);
    // So that nothing moves but the bar while the number gets longer.
    percent_->SetWidth(std::ceil(TextBlock(L"100%", TextStyle::Strong).Measure(kUnbounded).w));
}

void NoticeView::Set(const Notice& n) {
    const bool icon = !n.iconPath.empty(), off = n.tone == Notice::Tone::Off;
    icon_->SetVisible(icon);
    icon_->SetProgram(n.iconPath);
    glyph_->SetVisible(!icon && (n.glyph || !n.iconText.empty()));
    glyph_->SetGlyph(n.glyph);
    glyph_->SetIconText(n.iconText);
    glyph_->SetColor(off ? theme::kOff : n.tone == Notice::Tone::Quiet ? theme::kTextDim : theme::kText);
    words_->title->SetText(n.title);
    const auto width = [](const std::wstring& text, TextStyle style) { return text.empty() ? 0 : std::ceil(TextBlock(text, style).Measure(kUnbounded).w); };
    const float room = kMaxWidth - kPaddingLeft - kPaddingRight - (icon ? kPicture : kGlyphSize + kGlyphMargin) - kGaps, title = width(n.title, TextStyle::Strong);
    words_->text->SetText(FitNames(n.text, n.names, [&](const std::wstring& text) {
        const float w = width(text, TextStyle::Body);
        return TitleWidth(room, title, w) + kBetween + w <= room;
    }));
    words_->text->SetVisible(!n.text.empty());
    words_->text->SetColor(off ? theme::kOff : theme::kTextDim);
    bar_->SetVisible(n.level.has_value());
    percent_->SetVisible(n.level.has_value());
    if (!n.level) return;
    bar_->Set(*n.level, off);
    percent_->SetText(Fmt(L"%d%%", n.level->percent));
    percent_->SetColor(off ? theme::kTextDim : theme::kText);
}

void NoticeView::Bar::Set(const Notice::Level& level, bool muted) {
    if (level.percent == level_.percent && level.most == level_.most && muted == muted_) return;
    level_ = level;
    muted_ = muted;
    Invalidate();
}

void NoticeView::Bar::Paint(Canvas& canvas) {
    const Rect r = LocalBounds();
    constexpr float kThick = 6, kMark = 2;
    const Rect track{0, canvas.Snap((r.h - kThick) / 2), r.w, kThick};
    canvas.Fill(track, kThick / 2, theme::Surface().track);
    const auto at = [&](int percent) { return canvas.Snap(r.w * std::clamp(percent, 0, 100) / 100); };
    if (level_.percent > 0) canvas.Fill({0, track.y, std::max(kThick, at(level_.percent)), kThick}, kThick / 2, muted_ ? White(0.26f) : theme::Accent().bright);
    if (level_.most < 100) canvas.Fill({at(level_.most), 0, kMark, r.h}, kMark / 2, theme::kTextDim);
}

NoticeView::Words::Words() : title(&Add<Label>(L"", TextStyle::Strong)), text(&Add<Label>(L"", TextStyle::Body)) {}

Size NoticeView::Words::OnMeasure(Size available) {
    const Size a = title->Measure({kUnbounded, available.h}), b = text->Measure({kUnbounded, available.h});
    return {std::min(available.w, a.w + (text->Visible() ? kBetween + b.w : 0)), std::max(a.h, b.h)};
}

void NoticeView::Words::OnLayout() {
    const Size size = GetSize(), a = title->Measure({kUnbounded, size.h}), b = text->Measure({kUnbounded, size.h});
    const float width = TitleWidth(size.w, a.w, text->Visible() ? b.w : 0);
    title->Arrange({0, (size.h - a.h) / 2, width, a.h});
    if (text->Visible()) text->Arrange({width + kBetween, (size.h - b.h) / 2, std::max(0.0f, size.w - width - kBetween), b.h});
}

float NoticeCard::Hold(const Notice& n) {
    // A Chinese character takes about as long to read as two or three Latin letters. Fifteen of them are read
    // in the usual moment.
    float length = 0;
    for (const std::wstring* s : {&n.title, &n.text})
        for (const wchar_t c : *s) length += c >= 0x2E80 ? 1.0f : 0.4f;
    return std::clamp(kMinHold + 0.06f * (length - 15), kMinHold, kMaxHold);
}

void NoticeCard::Show(const Notice& n) {
    // A key that is held changes it thirty times a second.
    const bool goesOn = n.level && Visible();
    Display(n);
    if (!goesOn) Log(L"notice: %ls: %ls", n.title.c_str(), n.text.c_str());
}

// Where a card of `card` may be: in the middle, so far above the taskbar, with room round it for the shadow and below it
// for the way it comes. The window has room for the widest card and stays put: a wider or narrower one only moves the
// layer in it, together with its new picture, where a window that changed size would flicker.
static bool Put(Window& window, HMONITOR monitor, float widest, float high, float above) {
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) return false;
    const float scale = MonitorScale(monitor);
    const auto px = [&](float dips) { return static_cast<int>(std::lround(dips * scale)); };
    const float room = std::ceil(theme::kNoticeShadow.Extent());
    const RECT& work = info.rcWork;
    const int width = px(widest + 2 * room), height = px(high + 2 * room + kRise);
    const int left = (work.left + work.right - width) / 2, top = work.bottom - px(above) + px(room) - height;
    window.SetBounds({left, top, left + width, top + height});
    return true;
}

// The card in the middle of such a window, at the end of its way.
static Rect InTheMiddle(const Scene& scene, Size card) {
    return {(scene.GetSize().w - card.w) / 2, scene.GetSize().h - std::ceil(theme::kNoticeShadow.Extent()) - card.h, card.w, card.h};
}

static void ComeIn(Layer& layer, const Rect& place) {
    layer.SetBounds(place.Offset({0, kRise}));
    layer.SetScaleOrigin({place.w / 2, place.h});
    layer.FadeTo(0, 0);
    layer.ScaleTo(0.96f, 0);
    const float seconds = theme::Seconds(kIn);
    layer.MoveTo(place.Origin(), seconds);
    layer.FadeTo(1, seconds);
    layer.ScaleTo(1, seconds);
}

static HMONITOR MonitorOf(HWND window) {
    if (window && IsWindow(window)) return MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    POINT cursor{};
    GetCursorPos(&cursor);
    return MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
}

bool NoticeCard::Place(HMONITOR monitor) {
    return Put(*window_, monitor, kMaxWidth, kHeight, kAboveTaskbar + (Staying() && monitor == lowMonitor_ ? OngoingView::Height(ongoing_) + theme::kGap : 0));
}

void NoticeCard::Display(const Notice& n) {
    if (!window_) {
        window_ = std::make_unique<Window>();
        if (!window_->Create({.mouseThrough = true, .title = L"SoundHUD notice"})) {
            window_.reset();
            return;
        }
        layer_ = &window_->GetScene().AddLayer();
        layer_->SetOutset(theme::kNoticeShadow.Extent());
        view_ = &layer_->SetRoot<NoticeView>();
    }

    const HMONITOR monitor = MonitorOf(n.window);
    if (!Place(monitor)) return;
    Scene& scene = window_->GetScene();
    view_->Set(n);
    const float room = scene.GetSize().w - 2 * std::ceil(theme::kNoticeShadow.Extent());
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    const float work = static_cast<float>(info.rcWork.right - info.rcWork.left) / scene.Scale();
    const Size size = layer_->Measure({std::min(room, work - 2 * theme::kGap), kHeight});
    const Rect place = InTheMiddle(scene, size);

    const bool fresh = !window_->Shown() || monitor != monitor_;
    monitor_ = monitor;
    if (fresh) {
        ComeIn(*layer_, place);
    } else if (const Cubic rising = layer_->Y().Rest(scene.Now()); rising.seconds > 0) {
        // Another one before this one has arrived: what is left of the way, with the new card.
        layer_->SetBounds({place.x, rising.c0, place.w, place.h});
        layer_->MoveTo(place.Origin(), rising.seconds);
    } else {
        layer_->SetBounds(place);
        if (layer_->Opacity().Target() < 1) layer_->FadeTo(1, 0);  // it was leaving: back at once
    }
    scene.Cancel(timer_);
    timer_ = scene.After(kIn + Hold(n), [this] { Leave(); });
    window_->Show();
}

void NoticeCard::Leave() {
    const float seconds = theme::Seconds(kOut);
    layer_->FadeTo(0, seconds, kEaseIn);
    timer_ = window_->GetScene().After(seconds + 0.02, [this] { window_->Hide(); });
}

// ---------------------------------------------------------------- what stays

std::wstring RunningTime(double seconds) {
    const int all = static_cast<int>(std::max(0.0, std::floor(seconds + 1e-6)));
    const int hours = all / 3600, minutes = all / 60 % 60;
    return hours ? Fmt(L"%d:%02d:%02d", hours, minutes, all % 60) : Fmt(L"%d:%02d", minutes, all % 60);
}

void OngoingView::Dot::SetLit(bool lit) {
    if (std::exchange(lit_, lit) != lit) Invalidate();
}

void OngoingView::Dot::Paint(Canvas& canvas) {
    const Rect r = LocalBounds();
    canvas.Circle(r.Center(), r.w / 2, lit_ ? theme::kOff : theme::kTextFaint);
}

OngoingView::OngoingView() : Card(&theme::Surfaces::solid, theme::kRadiusPanel, theme::kNoticeShadow) {
    SetMaxWidth(kLowWidth);
    SetPadding({13, (kLowHeight - kLowMore) / 2, 14, (kLowHeight - kLowMore) / 2});
    for (Line*& line : lines_) line = &Add<Line>();
}

float OngoingView::Height(const All& ongoing) {
    return kLowHeight + kLowMore * static_cast<float>(std::max<ptrdiff_t>(std::ranges::count_if(ongoing, [](const auto& o) { return o.has_value(); }), 1) - 1);
}

void OngoingView::Set(const All& ongoing) {
    SetHeight(Height(ongoing));
    for (size_t i = 0; i < kGoings; ++i) {
        lines_[i]->SetVisible(ongoing[i].has_value());
        if (ongoing[i]) lines_[i]->Set(*ongoing[i]);
    }
}

OngoingView::Line::Line() : Row(theme::kGap) {
    SetHeight(kLowMore);
    dot_ = &Add<Dot>();
    title_ = &Add<Label>(L"", TextStyle::Body);
    title_->SetGrow(1);  // where there is too little room, it is the one to be cut short
    time_ = &Add<Label>(L"", TextStyle::Strong);
    trouble_ = &Add<Label>(L"", TextStyle::Body);
    trouble_->SetColor(theme::kOff);
}

void OngoingView::Line::Set(const Ongoing& o) {
    dot_->SetLit(!o.trouble);
    title_->SetText(o.name.empty() ? Tr(o.title) : o.name);
    const std::wstring time = RunningTime(o.seconds ? o.seconds() : 0);
    if (time.size() != time_->Text().size()) {
        // As wide as the widest digits would be, so that the card does not change its width every second.
        float widest = 0;
        for (wchar_t digit = L'0'; digit <= L'9'; ++digit) {
            std::wstring all = time;
            for (wchar_t& c : all)
                if (c != L':') c = digit;
            widest = std::max(widest, TextBlock(all, TextStyle::Strong).Measure(kUnbounded).w);
        }
        time_->SetWidth(std::ceil(widest) + 1);  // and one where pairs of them stand further apart
    }
    time_->SetText(time);
    trouble_->SetText(o.trouble ? Tr(*o.trouble) : L"");
    trouble_->SetVisible(o.trouble.has_value());
}

const Ongoing* NoticeCard::Staying() const {
    for (const auto& o : ongoing_)
        if (o) return &*o;
    return nullptr;
}

void NoticeCard::Stay(const std::optional<Ongoing>& ongoing, Going line) {
    const bool was = Staying();
    std::optional<Ongoing>& mine = ongoing_[static_cast<size_t>(line)];
    const bool another = mine.has_value() != ongoing.has_value();  // line than before
    if (!ongoing && !mine) return;
    mine = ongoing;
    if (!Staying()) {
        if (!low_) return;
        Log(L"notice: what stayed goes");
        const float seconds = theme::Seconds(kOut);
        lowLayer_->FadeTo(0, seconds, kEaseIn);
        low_->GetScene().Cancel(lowTimer_);
        lowTimer_ = low_->GetScene().After(seconds + 0.02, [this] { low_->Hide(); });
        return;
    }
    if (!low_) {
        low_ = std::make_unique<Window>();
        if (!low_->Create({.mouseThrough = true, .title = L"SoundHUD recording"})) {
            low_.reset();
            return;
        }
        low_->onMonitorsChanged = [this] {
            if (Staying()) PlaceLow();
        };
        lowLayer_ = &low_->GetScene().AddLayer();
        lowLayer_->SetOutset(theme::kNoticeShadow.Extent());
        lowView_ = &lowLayer_->SetRoot<OngoingView>();
    }
    if (another) Log(L"notice: %ls %ls", (ongoing && !ongoing->name.empty() ? ongoing->name : ongoing ? Tr(ongoing->title) : L"one line").c_str(), ongoing ? L"stays" : L"goes");
    if (!was) {
        lowMonitor_ = MonitorOf(Staying()->window);
        lowView_->Set(ongoing_);
        PlaceLow();
        ComeIn(*lowLayer_, lowLayer_->Bounds());
        low_->Show();
    }
    // One that is there already makes room.
    if (another && Visible() && monitor_ == lowMonitor_) Place(monitor_);
    Tick();
}

// The window always has room for every line, so that it does not change its size when there is one more.
void NoticeCard::PlaceLow() {
    if (!Put(*low_, lowMonitor_, kLowWidth, kLowRoom, kAboveTaskbar)) {  // the monitor has gone
        lowMonitor_ = MonitorOf(Staying()->window);
        if (!Put(*low_, lowMonitor_, kLowWidth, kLowRoom, kAboveTaskbar)) return;
    }
    lowLayer_->SetBounds(InTheMiddle(low_->GetScene(), lowLayer_->Measure({kLowWidth, kLowRoom})));
}

// Says the next second, and sees to it that it can be seen: the overlay comes up over everything, over this too.
void NoticeCard::Tick() {
    Scene& scene = low_->GetScene();
    scene.Cancel(lowTimer_);
    if (!Staying()) return;
    lowView_->Set(ongoing_);
    const Rect place = InTheMiddle(scene, lowLayer_->Measure({kLowWidth, kLowRoom}));
    if (const Rect now = lowLayer_->Bounds(); place.w != now.w || place.h != now.h) lowLayer_->SetBounds(place);
    RECT own{}, other{}, both{};
    GetWindowRect(low_->Handle(), &own);
    for (HWND h = GetWindow(low_->Handle(), GW_HWNDPREV); h; h = GetWindow(h, GW_HWNDPREV)) {
        DWORD process = 0;
        GetWindowThreadProcessId(h, &process);
        if (process != GetCurrentProcessId() || !IsWindowVisible(h) || !GetWindowRect(h, &other) || !IntersectRect(&both, &own, &other)) continue;
        SetWindowPos(low_->Handle(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        break;
    }
    double next = 1;  // until a line has another second to say
    for (const auto& o : ongoing_) {
        if (!o || !o->seconds) continue;
        const double now = std::max(0.0, o->seconds());
        next = std::min(next, std::floor(now) + 1 - now);
    }
    lowTimer_ = scene.After(next + 0.01, [this] { Tick(); });
}

}  // namespace soundhud::ui
