#include "widgets/media_widget.h"

#include <d2d1_1.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

#include "core/tr.h"
#include "ui/canvas.h"
#include "ui/picture.h"
#include "ui/scene.h"
#include "ui/theme.h"
#include "widgets/backdrop.h"
#include "widgets/card_settings.h"
#include "widgets/ink_lines.h"
#include "widgets/inks.h"
#include "widgets/outlines.h"
#include "widgets/setting_lines.h"

namespace soundhud::widgets {

using namespace ui;

// ---------------------------------------------------------------- where things go

namespace {

constexpr float kLeastType = 11, kMostType = 40;
constexpr float kArtist = 0.8f;       // the type of the artist, in parts of the title's
constexpr float kLine = 1.35f;        // the height of a line, in parts of its type
constexpr float kWide = 1.8f;         // from here on the cover is at the left: the width, in heights
constexpr float kLeastCoverTop = 36;  // above the words, a smaller one is none

float ArtistType(float title) { return std::max(10.0f, title * kArtist); }
float BarHeight(float type) { return std::clamp(type * 0.24f, 3.0f, 10.0f); }

// The words in the middle of the height, and the bar at the bottom edge, where the cover ends as well. So neither an artist
// nor an end that becomes known a moment later moves anything.
void PlaceWords(MediaPlan* plan, const Rect& box, float type, bool artist) {
    const float bar = BarHeight(type), second = ArtistType(type);
    const auto free = [&](float words) { return (box.h - words) / 2; };
    const bool two = artist && free((type + second) * kLine) >= bar + 2;
    const float words = (two ? type + second : type) * kLine, top = box.y + free(words);
    plan->titleType = type;
    plan->artistType = second;
    plan->title = {box.x, top, box.w, type * kLine};
    if (two) plan->artist = {box.x, top + type * kLine, box.w, second * kLine};
    if (free(words) >= bar + 2) plan->bar = {box.x, box.Bottom() - bar, box.w, bar};
}

}  // namespace

MediaPlan PlanMedia(Size room, bool artist) {
    MediaPlan plan;
    if (room.w <= 0 || room.h <= 0) return plan;
    const float beside = std::clamp(std::min(room.h * 0.25f, room.w * 0.075f), kLeastType, kMostType);
    if (room.w < room.h * kWide) {
        const float type = std::clamp(std::min(room.w * 0.08f, room.h * 0.085f), kLeastType, kMostType);
        const float bar = BarHeight(type), second = ArtistType(type), over = type * 0.7f, under = type * 0.6f;
        // As much is left for the artist when there is none: the cover is as large with the next piece.
        for (const bool two : {true, false}) {
            const float words = (two ? type + second : type) * kLine, below = over + words + under + bar;
            const float side = std::floor(std::min(room.w, room.h - below));
            if (side < kLeastCoverTop) continue;
            float y = std::floor((room.h - side - below) / 2);
            plan = {.titleType = type, .artistType = second, .above = true};
            plan.cover = {std::floor((room.w - side) / 2), y, side, side};
            y += side + over;
            const bool both = two && artist;
            plan.title = {0, y + (both ? 0 : (words - type * kLine) / 2), room.w, type * kLine};
            if (both) plan.artist = {0, y + type * kLine, room.w, second * kLine};
            // As long as the cover is wide, or a little longer under a small one.
            const float length = std::min(room.w, std::max(side, room.w * 0.6f));
            plan.bar = {std::floor((room.w - length) / 2), y + words + under, length, bar};
            return plan;
        }
        PlaceWords(&plan, {0, 0, room.w, room.h}, beside, artist);
        return plan;
    }
    const float side = std::floor(std::min(room.h, room.w * 0.45f)), gap = std::clamp(room.h * 0.18f, 6.0f, 24.0f), x = side + gap;
    if (room.w - x < beside * 5) {
        PlaceWords(&plan, {0, 0, room.w, room.h}, beside, artist);
        return plan;
    }
    plan.cover = {0, std::floor((room.h - side) / 2), side, side};
    PlaceWords(&plan, {x, plan.cover.y, room.w - x, side}, beside, artist);
    return plan;
}

MediaProgress ProgressOf(const media::Player& player, media::Clock::time_point now, int pixels) {
    const double length = static_cast<double>(player.duration.count());
    if (length <= 0 || pixels <= 0) return {};
    const double at = static_cast<double>(media::PositionAt(player, now).count()), each = length / pixels;
    MediaProgress p{.full = std::clamp(static_cast<int>(at / each), 0, pixels)};
    if (player.playback != media::Playback::Playing || player.rate <= 0 || p.full >= pixels) return p;
    // Positions are in whole milliseconds: one more, so that it has really got there.
    p.next = (std::ceil((p.full + 1) * each) - at + 1) / 1000 / player.rate;
    return p;
}

namespace {

constexpr wchar_t kNote = 0xE8D6;  // MusicInfo, as on the panel Media
constexpr float kRadius = 6;       // of the cover
constexpr float kCoverHalo = 3;
constexpr float kPausedOpacity = 0.5f;
constexpr double kPausedFor = 10;    // seconds until it goes: a gap between two pieces, or a word with somebody, is shorter
constexpr double kCoverComes = 0.7;  // many players tell the title first and have the cover a moment later

bool Rests(const media::Player& p) { return p.playback == media::Playback::Paused || p.playback == media::Playback::Stopped; }

// ---------------------------------------------------------------- what is seen

// The cover, or else the icon of the player on a neutral tile; or a note, where it has none either.
class CoverView : public View {
public:
    CoverView() {
        art_ = &Add<Artwork>(kNote, kRadius);
        art_->SetVisible(false);
    }

    std::function<void()> onCover;  // Cover is another one

    void SetGround(Ground ground) {
        if (ground == ground_) return;
        Invalidate();  // with the halo that it had
        ground_ = ground;
        Invalidate();
    }
    void SetCover(std::shared_ptr<const media::Cover> cover) {
        if (cover) {
            leaving_.reset();
            art_->SetSource(cover);
            art_->SetVisible(true);
            Tell(std::move(cover));
            return;
        }
        if (!art_->Visible() || leaving_) return;
        // The one of the last piece stays for a moment. Or the icon would flash up between any two pieces.
        Scene* scene = GetScene();
        if (!scene) return Drop();
        leaving_ = std::make_shared<int>(0);
        scene->After(kCoverComes, [this, leaving = std::weak_ptr<int>(leaving_)] {
            if (!leaving.expired()) Drop();
        });
    }
    void Drop() {
        leaving_.reset();
        art_->SetSource(nullptr);
        art_->SetVisible(false);
        Invalidate();
        Tell(nullptr);
    }
    const std::shared_ptr<const media::Cover>& Cover() const { return cover_; }  // that is to be seen
    // Where the icon is to be had. Nothing: that is not known yet. Empty: nowhere.
    void SetProgram(std::optional<std::wstring> program) {
        if (program == program_) return;
        program_ = std::move(program);
        icon_.reset();
        asked_ = 0;
        Invalidate();
        Ask();
    }
    bool ShowsCover() const { return art_->Visible(); }

protected:
    void OnLayout() override {
        art_->Arrange(LocalBounds());
        Ask();
    }
    float PaintOutset() const override { return NeedsEdge(ground_) ? kCoverHalo : 0; }
    void Paint(Canvas& canvas) override {
        const Rect all = LocalBounds();
        const bool light = ground_ == Ground::Light;
        if (NeedsEdge(ground_)) {
            HaloOf(kCoverHalo, [&](float wider, Color dark) { canvas.Fill(all.Outset(wider / 2), kRadius + wider / 2, dark); });
            canvas.Fill(all, kRadius, PaletteOf(ground_).disc);
        }
        if (art_->Visible()) return;
        canvas.Fill(all, kRadius, light ? PaletteOf(ground_).disc : theme::kControl);
        if (!icon_) return;
        if (*icon_) canvas.Image(*icon_, canvas.Snap(IconIn(all)));
        else canvas.GlyphInTheMiddle(kNote, all, std::max(12.0f, std::round(all.w * 0.4f / 4) * 4), light ? PaletteOf(ground_).sign : White(0.6f));
    }

private:
    void Tell(std::shared_ptr<const media::Cover> cover) {
        // Players send the same picture again with every change of anything.
        if (cover == cover_ || (cover && cover_ && *cover == *cover_)) return;
        cover_ = std::move(cover);
        Call(onCover);
    }
    static Rect IconIn(const Rect& all) {
        const float side = std::round(all.w * 0.56f);
        return {all.x + (all.w - side) / 2, all.y + (all.h - side) / 2, side, side};
    }
    void Ask() {
        const int size = static_cast<int>(std::lround(IconIn(LocalBounds()).w * Scale()));
        if (!program_ || size <= 0 || size == asked_) return;
        asked_ = size;
        std::shared_ptr<const Pixels> now;
        reading_ = std::make_shared<int>(0);
        if (program_icons::Get(*program_, size, &now, [this, reading = std::weak_ptr<int>(reading_)](std::shared_ptr<const Pixels> icon) {
                if (reading.expired()) return;
                icon_ = std::move(icon);
                Invalidate();
            }))
            icon_ = std::move(now);
    }

    Artwork* art_;
    std::shared_ptr<const media::Cover> cover_;
    Ground ground_ = Ground::Dark;
    std::optional<std::wstring> program_;
    std::optional<std::shared_ptr<const Pixels>> icon_;  // nothing: it is still being read
    int asked_ = 0;                                      // the size in pixels
    std::shared_ptr<int> reading_;
    std::shared_ptr<int> leaving_;  // while the last cover is about to go
};

// How far it is. It looks at the clock when the next pixel is due, and is painted again for that alone.
class ProgressView : public View {
public:
    explicit ProgressView(std::function<media::Clock::time_point()> clock) : clock_(std::move(clock)) {}

    void Show(const media::Player* player, const Inks& inks, Ground ground) {
        player_.reset();
        if (player && player->duration.count() > 0) player_ = *player;
        Invalidate();  // with the halo that it had
        ground_ = ground;
        inks_ = inks;
        Invalidate();
        Wait();
    }
    // Stays where it is.
    void Hold() {
        if (!player_) return;
        player_->position = media::PositionAt(*player_, clock_());
        player_->playback = media::Playback::Paused;
        Wait();
    }

protected:
    void OnAttached() override { Wait(); }
    void OnLayout() override { Wait(); }
    float PaintOutset() const override { return NeedsEdge(ground_) ? kBarHalo : 0; }
    void Paint(Canvas& canvas) override {
        if (player_) PaintBar(canvas, LocalBounds(), static_cast<float>(full_) / std::max(1, Pixels()), inks_.Now(ground_), ground_);
    }

private:
    int Pixels() const { return static_cast<int>(std::lround(GetSize().w * Scale())); }
    void Wait() {
        Scene* scene = GetScene();
        if (!scene) return;
        scene->Cancel(std::exchange(timer_, 0));
        if (!player_) return;
        const MediaProgress now = ProgressOf(*player_, clock_(), Pixels());
        if (std::exchange(full_, now.full) != now.full) Invalidate();
        if (now.next < 0) return;
        timer_ = scene->After(std::max(now.next, 1 / 60.0), [this, alive = std::weak_ptr<int>(alive_)] {
            if (!alive.expired()) Wait();
        });
    }

    const std::function<media::Clock::time_point()> clock_;
    const std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    std::optional<media::Player> player_;  // only one that says how long its piece is
    Inks inks_;
    Ground ground_ = Ground::Dark;
    int full_ = 0;
    Scene::Timer timer_ = 0;
};

class MediaView : public View {
public:
    explicit MediaView(std::function<media::Clock::time_point()> clock) {
        cover_ = &Add<CoverView>();
        title_ = &Add<OutlinedText>();
        artist_ = &Add<OutlinedText>();
        bar_ = &Add<ProgressView>(std::move(clock));
    }
    std::function<void()> onAttached;

    void Show(const media::Player& p, const std::optional<std::wstring>& program, const Inks& inks, Ground ground) {
        ShowWords(!p.title.empty() ? p.title : !p.artist.empty() ? p.artist : p.name, p.title.empty() ? L"" : p.artist, ground);
        cover_->SetProgram(program);
        cover_->SetCover(p.cover);
        bar_->Show(&p, inks, ground);
        Dim(Rests(p) ? kPausedOpacity : 1);
    }
    // On the overlay something has to be there to take hold of.
    void ShowNothing(const Inks& inks, Ground ground) {
        ShowWords(Tr(Str::NothingPlaying), L"", ground);
        cover_->SetProgram(L"");
        cover_->Drop();
        bar_->Show(nullptr, inks, ground);
        Dim(kPausedOpacity);
    }
    void Hold() { bar_->Hold(); }
    CoverView& Cover() const { return *cover_; }

protected:
    void OnAttached() override { Call(onAttached); }
    void OnLayout() override {
        // What lies on the screen itself has a halo, and the window ends where the widget does.
        const Size size = GetSize();
        const float edge = !HasMargin(ground_) ? std::clamp(std::min(size.w, size.h) * 0.05f, 2.0f, 6.0f) : 0;
        const Rect room = LocalBounds().Inset(edge);
        const MediaPlan plan = PlanMedia({room.w, room.h}, !artist_->Text().empty());
        const auto place = [&](View* view, const Rect& at) {
            view->SetVisible(!at.Empty());
            if (!at.Empty()) view->Arrange(at.Offset(room.Origin()));
        };
        const TextAlign align = plan.above ? TextAlign::Center : TextAlign::Near;
        title_->SetType(plan.titleType, align);
        artist_->SetType(plan.artistType, align);
        place(cover_, plan.cover);
        place(title_, plan.title);
        place(artist_, plan.artist);
        place(bar_, plan.bar);
    }
    void OnFrame(double now) override {
        Invalidate();
        if (dim_.Moving(now)) RequestFrame();
    }
    void Paint(Canvas& canvas) override { canvas.PushOpacity(dim_.At(Now())); }
    void PaintOver(Canvas& canvas) override { canvas.PopOpacity(); }

private:
    void ShowWords(const std::wstring& title, const std::wstring& artist, Ground ground) {
        title_->SetText(title);
        artist_->SetText(artist);
        title_->SetLook(PaletteOf(ground).words, NeedsEdge(ground));
        artist_->SetLook(PaletteOf(ground).second, NeedsEdge(ground));
        cover_->SetGround(ground);
        ground_ = ground;
        InvalidateLayout();
    }
    void Dim(float to) {
        if (to == dim_.Target()) return;
        if (GetScene()) Animate(dim_, to, theme::kFade);
        else dim_.Set(to);
    }

    CoverView* cover_;
    OutlinedText* title_;
    OutlinedText* artist_;
    ProgressView* bar_;
    Ground ground_ = Ground::Dark;
    Transition dim_{1};
};

// ---------------------------------------------------------------- the widget

bool Fades(const json::Value& settings) { return settings[L"fade"].AsBool(false); }

class MediaWidget : public Widget {
public:
    MediaWidget(std::shared_ptr<PlayerControl> players, std::function<media::Clock::time_point()> clock, const json::Value& settings, Ground ground)
        : players_(std::move(players)), clock_(std::move(clock)), inks_(LoadInks(settings)), fade_(Fades(settings)), ground_(ground) {
        subscription_ = players_->Subscribe(media::Detail::Covers, [this](const media::State&) {
            Look();
            Settle();
        });
        Look();  // if somebody else has been following the players, they are known already
        gone_ = Gone();
    }

    std::unique_ptr<View> CreateView(bool fades) override {
        auto view = std::make_unique<MediaView>(clock_);
        view_ = view.get();
        view_->onAttached = [this] { Wait(); };
        fades_ = fades;
        gone_ = Gone();
        Show();
        cover_ = view_->Cover().Cover();
        view_->Cover().onCover = [this] {
            cover_ = view_->Cover().Cover();
            Call(onChanged);
        };
        return view;
    }
    void DestroyView() override {
        if (Scene* scene = view_->GetScene()) scene->Cancel(timer_);
        timer_ = 0;
        view_->onAttached = nullptr;
        view_->Cover().onCover = nullptr;
        view_ = nullptr;
    }
    void Apply(const json::Value& settings, Ground ground) override {
        inks_ = LoadInks(settings);
        fade_ = Fades(settings);
        ground_ = ground;
        Settle();
    }
    bool WantsToFade() const override { return gone_; }
    std::shared_ptr<const media::Cover> GetCover() const override { return cover_; }

private:
    void Look() {
        if (!players_->Now().known) return;
        const bool first = !std::exchange(known_, true);
        const media::Player* p = players_->Current();
        if (!p) return player_.reset();
        // One that was paused before anybody looked has been so for who knows how long.
        if (Rests(*p) && (!player_ || !Rests(*player_)))
            since_ = first ? clock_() - std::chrono::seconds(static_cast<int>(kPausedFor)) : clock_();
        player_ = *p;
    }
    double Left() const { return kPausedFor - std::chrono::duration<double>(clock_() - since_).count(); }
    bool Gone() const { return !player_ || (fade_ && Rests(*player_) && Left() <= 0); }

    void Settle() {
        const bool gone = Gone(), other = std::exchange(gone_, gone) != gone;
        Show();
        Wait();
        if (other) Call(onChanged);
    }
    void Show() {
        if (!view_) return;
        if (gone_ && fades_) return view_->Hold();  // what was there last fades away
        if (!player_) return view_->ShowNothing(inks_, ground_);
        FindIcon();
        view_->Show(*player_, program_, inks_, ground_);
    }
    // Until it has been paused for long enough.
    void Wait() {
        Scene* scene = view_ ? view_->GetScene() : nullptr;
        if (!scene) return;
        scene->Cancel(std::exchange(timer_, 0));
        if (!fades_ || !fade_ || gone_ || !player_ || !Rests(*player_)) return;
        timer_ = scene->After(std::max(0.0, Left()) + 0.02, [this, alive = std::weak_ptr<int>(alive_)] {
            if (!alive.expired()) Settle();
        });
    }
    // Only for a piece without a cover, and once for each player.
    void FindIcon() {
        if (player_->cover || playerOf_ == player_->ref.id) return;
        playerOf_ = player_->ref.id;
        program_.reset();
        players_->FindProgram(playerOf_, [this, id = playerOf_, alive = std::weak_ptr<int>(alive_)](const std::wstring& path) {
            if (alive.expired() || id != playerOf_) return;
            program_ = path;
            if (view_ && player_ && !gone_) view_->Show(*player_, program_, inks_, ground_);
        });
    }

    const std::shared_ptr<PlayerControl> players_;
    const std::function<media::Clock::time_point()> clock_;
    Inks inks_;
    bool fade_;
    Ground ground_;

    bool known_ = false;
    std::optional<media::Player> player_;    // the one that commands go to
    media::Clock::time_point since_{};       // when it was paused
    bool gone_ = true;                       // nothing to see, as was last told
    std::wstring playerOf_;                  // whose icon this is
    std::optional<std::wstring> program_;

    const std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    std::shared_ptr<void> subscription_;
    MediaView* view_ = nullptr;
    std::shared_ptr<const media::Cover> cover_;  // in it: a moment longer than that of the piece
    bool fades_ = false;
    Scene::Timer timer_ = 0;
};

// ---------------------------------------------------------------- its type

// Lines stand for the words: nobody's music.
class MediaMiniature : public Miniature {
public:
    void Show(const json::Value& settings, Backing backing) override {
        inks_ = LoadInks(settings);
        backing_ = backing;
        Invalidate();
    }

protected:
    void Paint(Canvas& canvas) override {
        const Size size = GetSize();
        const float h = std::min(size.h, size.w / 2.6f);
        const Rect all{0, (size.h - h) / 2, size.w, h};
        const Rect cover = canvas.Snap(Rect{all.x, all.y, h, h});
        const Ground ground = GroundOf(backing_);
        if (backing_ == Backing::Cover) {
            PaintSunset(canvas, cover);
        } else {
            canvas.Fill(cover, kRadius, NeedsEdge(ground) ? PaletteOf(ground).disc : PaletteOf(ground).track);
            canvas.GlyphInTheMiddle(kNote, cover, std::max(12.0f, std::round(h * 0.45f / 4) * 4), MiniatureWords(ground, 0.8f));
        }
        const float x = cover.Right() + h * 0.24f, w = all.Right() - x, line = std::max(3.0f, h * 0.12f);
        canvas.Fill({x, all.y + h * 0.16f, w * 0.78f, line}, line / 2, MiniatureWords(ground, 0.8f));
        canvas.Fill({x, all.y + h * 0.42f, w * 0.5f, line}, line / 2, MiniatureWords(ground, 0.4f));
        PaintBar(canvas, {x, all.Bottom() - line, w, line}, 0.4f, inks_.Now(ground), ground);
    }

private:
    // A cover that is made up, whose colours are those of TonesOfSunset.
    static void PaintSunset(Canvas& canvas, const Rect& r) {
        using Microsoft::WRL::ComPtr;
        ComPtr<ID2D1Factory> factory;
        ComPtr<ID2D1RoundedRectangleGeometry> shape;
        canvas.Fill(r, kRadius, kSunset[0]);
        canvas.D2D()->GetFactory(&factory);
        const float radius = std::min(kRadius, r.h / 2);
        if (FAILED(factory->CreateRoundedRectangleGeometry({{r.x, r.y, r.Right(), r.Bottom()}, radius, radius}, &shape))) return;
        // Hills and the sea, each a straight edge that falls to the left, and nothing beyond the cover.
        const auto below = [&](float left, float right, Color color) {
            ComPtr<ID2D1PathGeometry> path, part;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
            sink->BeginFigure({r.x, r.y + r.h * left}, D2D1_FIGURE_BEGIN_FILLED);
            const D2D1_POINT_2F rest[] = {{r.Right(), r.y + r.h * right}, {r.Right(), r.Bottom()}, {r.x, r.Bottom()}};
            sink->AddLines(rest, 3);
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (FAILED(sink->Close()) || FAILED(factory->CreatePathGeometry(&part)) || FAILED(part->Open(&sink))) return;
            if (FAILED(path->CombineWithGeometry(shape.Get(), D2D1_COMBINE_MODE_INTERSECT, nullptr, sink.Get())) || FAILED(sink->Close())) return;
            canvas.D2D()->FillGeometry(part.Get(), canvas.Brush(color));
        };
        canvas.Circle({r.x + r.w * 0.68f, r.y + r.h * 0.32f}, r.w * 0.13f, kSunset[3]);
        below(0.53f, 0.36f, kSunset[1]);
        below(0.74f, 0.6f, kSunset[2]);
    }

    Inks inks_;
    Backing backing_ = Backing::Dark;
};

class MediaType : public WidgetType {
public:
    MediaType(std::shared_ptr<PlayerControl> players, std::function<media::Clock::time_point()> clock)
        : WidgetType({.id = L"media", .name = Str::NowPlaying, .glyph = kNote, .size = {300, 72}, .least = {64, 24}, .covers = true}),
          players_(std::move(players)),
          clock_(std::move(clock)) {}

    std::vector<std::wstring> NotStyle() const override { return {L"fade"}; }
    json::Value Complete(const json::Value& settings) const override {
        json::Value all = settings.IsObject() ? settings : json::Value::Object();
        SaveInks(LoadInks(all), &all);
        all.Set(L"fade", Fades(all));
        return all;
    }
    std::wstring Summary(const json::Value&) const override { return Tr(Str::NowPlaying); }
    std::vector<ReadyMade> ReadyMades() const override {
        return {{},
                {R"({ "colour": "white" })", {.background = Backing::Cover, .corners = 14}},
                {.look = {.background = Backing::Light, .corners = 14}},
                {R"({ "colour": "violet", "gradient": "amber" })", {.background = Backing::Gradient, .corners = 24}}};
    }
    std::unique_ptr<Miniature> CreateMiniature() const override { return std::make_unique<MediaMiniature>(); }
    std::unique_ptr<Widget> Start(const json::Value& settings, Ground ground) override {
        return std::make_unique<MediaWidget>(players_, clock_, settings, ground);
    }
    void AddControls(const CardParts& to, const json::Value& settings, Changed changed) override {
        const auto now = std::make_shared<CardSettings>(settings, std::move(changed));
        AddInkLines(to.color, now);
        AddSwitch(to.behavior, Tr(Str::FadeWhenPaused), Fades(settings), [now](bool on) { now->Set(L"fade", on); });
    }

private:
    const std::shared_ptr<PlayerControl> players_;
    const std::function<media::Clock::time_point()> clock_;
};

}  // namespace

std::unique_ptr<WidgetType> MakeMedia(std::shared_ptr<PlayerControl> players, std::function<media::Clock::time_point()> clock) {
    return std::make_unique<MediaType>(std::move(players), std::move(clock));
}

}  // namespace soundhud::widgets
