// Whether Windows shows anything transparent: what is asked of it, answered here.
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#include <utility>

#include "check.h"
#include "overlay/transparency.h"
#include "posted.h"

using namespace soundhud::overlay;
using namespace std::chrono_literals;

namespace {

struct FakeWindows {
    bool effects = true;
    std::array<bool, 2> refuses{};
    // What it says when it is asked, or nothing, as for a setting that this Windows does not have.
    std::array<std::optional<uint32_t>, 2> first{0u, 0u};
    std::array<std::function<void(uint32_t)>, 2> told;  // also after nobody listens any more: such a call can be under way
    int listening = 0, asked = 0;

    TransparencyOutside Outside(std::chrono::milliseconds wait = 5000ms) {
        return {.effectsOn = [this] { return effects; },
                .listen = [this](Saver saver, std::function<void(uint32_t)> to) -> std::function<void()> {
                    const auto i = static_cast<size_t>(saver);
                    ++asked;
                    if (refuses[i]) return {};
                    ++listening;
                    told[i] = std::move(to);
                    if (first[i]) told[i](*first[i]);
                    return [this] { --listening; };
                },
                .wait = wait};
    }
    // As Windows does it, from a thread of its own.
    void Say(Saver saver, uint32_t value) {
        std::thread([&] { told[static_cast<size_t>(saver)](value); }).join();
    }
};

}  // namespace

TEST(TransparencyIsShownWhileNothingTakesItAway) {
    const UiThread ui;
    for (const bool effects : {true, false}) {
        for (const std::optional<uint32_t> energy : {std::optional<uint32_t>{}, {0u}, {1u}, {2u}}) {
            for (const std::optional<uint32_t> battery : {std::optional<uint32_t>{}, {0u}, {1u}}) {
                FakeWindows windows{.effects = effects, .first = {energy, battery}};
                TransparencyWatch watch(windows.Outside(0ms));
                watch.Start({});
                const bool saver = energy.value_or(0) || battery.value_or(0);
                // With both, the effects are the reason that stays.
                CHECK(watch.Now() == (!effects ? Transparency::EffectsOff : saver ? Transparency::EnergySaver : Transparency::Shown));
            }
        }
    }
}

// What there is already has to be known before anything is blurred, and Windows says it on another thread.
TEST(TransparencyWaitsForTheFirstWordAboutTheEnergySaver) {
    const UiThread ui;
    FakeWindows windows;
    std::thread later;
    TransparencyOutside outside = windows.Outside();
    outside.listen = [&](Saver saver, std::function<void(uint32_t)> to) -> std::function<void()> {
        if (saver == Saver::Battery) return to(0), [] {};
        later = std::thread([to] {
            Sleep(40);
            to(1);
        });
        return [] {};
    };
    int changes = 0;
    TransparencyWatch watch(outside);
    watch.Start([&] { ++changes; });
    CHECK(watch.Now() == Transparency::EnergySaver);
    later.join();
    HandlePosted();
    CHECK(changes == 0 && watch.Now() == Transparency::EnergySaver);  // that was no change
}

// A Windows without the setting takes the question and never says anything. It is waited for once.
TEST(TransparencyDoesNotWaitAgainForWhatWindowsDoesNotHave) {
    const UiThread ui;
    FakeWindows windows{.first = {std::nullopt, 1u}};
    TransparencyWatch watch(windows.Outside(150ms));
    const auto start = [&] {
        const ULONGLONG from = GetTickCount64();
        watch.Start({});
        return GetTickCount64() - from;
    };
    CHECK(start() >= 100);
    CHECK(watch.Now() == Transparency::EnergySaver);  // the other one says so
    watch.Stop();
    windows.first[1] = 0;
    CHECK(start() < 100);
    CHECK(watch.Now() == Transparency::Shown);
    // It was only late: from then on it is waited for as before.
    windows.Say(Saver::Energy, 1);
    HandlePosted();
    CHECK(watch.Now() == Transparency::EnergySaver);
    watch.Stop();
    CHECK(start() >= 100);
}

TEST(TransparencyTellsWhenTheEnergySaverComesAndGoes) {
    const UiThread ui;
    FakeWindows windows;
    int changes = 0;
    TransparencyWatch watch(windows.Outside());
    watch.Start([&] { ++changes; });
    watch.Start([&] { changes += 100; });  // it listens already
    CHECK(windows.listening == 2 && windows.asked == 2 && watch.Now() == Transparency::Shown);
    windows.Say(Saver::Energy, 1);
    CHECK(changes == 0);  // it comes on the UI thread
    HandlePosted();
    CHECK(changes == 1 && watch.Now() == Transparency::EnergySaver);
    windows.Say(Saver::Energy, 2);   // more of the same
    windows.Say(Saver::Battery, 1);  // and the other setting too
    HandlePosted();
    windows.Say(Saver::Energy, 0);
    HandlePosted();
    CHECK(changes == 1 && watch.Now() == Transparency::EnergySaver);
    windows.Say(Saver::Battery, 0);
    HandlePosted();
    CHECK(changes == 2 && watch.Now() == Transparency::Shown);
    watch.Stop();
    CHECK(windows.listening == 0);
}

// The overlay may go, and SoundHUD with it, while something is on its way.
TEST(TransparencyHearsNothingAfterItHasStopped) {
    const UiThread ui;
    FakeWindows windows;
    int changes = 0;
    auto watch = std::make_unique<TransparencyWatch>(windows.Outside());
    watch->Start([&] { ++changes; });
    windows.Say(Saver::Energy, 1);  // posted, and not handled yet
    watch->Stop();
    HandlePosted();
    CHECK(changes == 0 && windows.listening == 0);
    // What Windows says late belongs to the last time, also when it listens again by then.
    const auto old = windows.told;
    watch->Start([&] { ++changes; });
    std::thread([&] { old[0](1); }).join();
    HandlePosted();
    CHECK(changes == 0 && watch->Now() == Transparency::Shown);
    windows.Say(Saver::Energy, 1);
    watch = nullptr;
    CHECK(windows.listening == 0);
    HandlePosted();
    std::thread([&] { old[0](1); }).join();
    HandlePosted();
    CHECK(changes == 0);
}

// When it hears of it the overlay may want no blur any more, and stop this.
TEST(TransparencyCanBeStoppedByWhoIsTold) {
    const UiThread ui;
    FakeWindows windows;
    int changes = 0;
    TransparencyWatch watch(windows.Outside());
    watch.Start([&] {
        ++changes;
        watch.Stop();
    });
    windows.Say(Saver::Energy, 1);
    HandlePosted();
    CHECK(changes == 1 && windows.listening == 0);
}

TEST(TransparencyGoesOnWhereWindowsWillNotTell) {
    const UiThread ui;
    FakeWindows windows{.refuses = {true, true}};
    TransparencyWatch watch(windows.Outside());
    const ULONGLONG from = GetTickCount64();
    watch.Start({});
    CHECK(GetTickCount64() - from < 2000 && watch.Now() == Transparency::Shown && windows.listening == 0);  // nothing to wait for
    windows.effects = false;
    CHECK(watch.Now() == Transparency::EffectsOff);
}

// The real one, which nothing is known about here but that it can be asked and left, as often as the overlay comes and goes.
TEST(TransparencyOfThisWindowsCanBeAskedAndLeft) {
    const UiThread ui;
    TransparencyWatch watch;
    for (int i = 0; i < 50; ++i) {
        watch.Start([] {});
        const Transparency now = watch.Now();
        CHECK(now == Transparency::Shown || now == Transparency::EffectsOff || now == Transparency::EnergySaver);
        watch.Stop();
    }
    HandlePosted();
}
