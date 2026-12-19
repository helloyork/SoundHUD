// The limit of an output device: what is turned down and when, also when somebody keeps turning it up.
#include <cmath>
#include <functional>
#include <string>

#include "check.h"
#include "rules/volume_limit.h"

using namespace soundhud;
using rules::VolumeLimit;

namespace {

// A device whose volume anybody can set, and the rule on it. A change takes `delay` to arrive.
struct Bench {
    VolumeLimit limit;
    DeviceSounds sounds{.devices = {{L"speakers", 0.5f, false}, {L"display", 0.5f, false}}, .current = L"speakers"};
    double now = 100;
    double again = 0;  // when it wants to look next; 0: not
    uint64_t tickets = 0;
    int turns = 0;
    int overridden = 0;
    bool refuses = false;
    float step = 0;  // the device takes multiples of this only

    float& Volume(size_t i = 0) { return sounds.devices[i].volume; }
    int Percent(size_t i = 0) { return static_cast<int>(std::lround(Volume(i) * 100)); }

    void Look() {
        const VolumeLimit::Step s = limit.Look(sounds, now);
        again = s.again > 0 ? now + s.again : 0;
        overridden += !s.overridden.empty();
        if (s.changes.empty()) return;
        limit.Asked(s, ++tickets);
        for (const SoundChange& c : s.changes) {
            ++turns;
            for (DeviceSound& d : sounds.devices)
                if (d.id == c.device && !refuses && (!c.from || std::fabs(*c.from - d.volume) < 0.002f))
                    d.volume = step > 0 ? std::round(*c.volume / step) * step : *c.volume;
        }
        sounds.applied = tickets;
        sounds.failed = refuses;
        Look();
    }
    // Somebody sets the volume.
    void Set(float volume, size_t i = 0) {
        Volume(i) = volume;
        Look();
    }
    void Pass(double seconds) {
        const double end = now + seconds;
        while (again > 0 && again <= end) {
            now = again;
            Look();
        }
        now = end;
    }
    // Somebody does this so many times a second, for so long. Returns the longest time the device was above `most`.
    double Insist(const std::function<void()>& what, double times, double seconds, int most) {
        double above = 0, longest = 0;
        for (double t = 0; t < seconds; t += 1 / times) {
            what();
            Pass(1 / times);
            above = Percent() > most ? above + 1 / times : 0;
            longest = std::max(longest, above);
        }
        return longest;
    }
};

}  // namespace

TEST(WhoeverTurnsADevicePastItsLimitIsUndoneAtOnce) {
    Bench b;
    b.limit.Set(L"speakers", 60);
    b.Look();
    CHECK(b.Percent() == 50 && b.turns == 0);
    b.Set(0.6f);
    CHECK(b.Percent() == 60 && b.turns == 0);
    b.Set(1.0f);
    CHECK(b.Percent() == 60 && b.turns == 1 && b.again == 0);
    // The other one has none.
    b.Set(1.0f, 1);
    CHECK(b.Percent(1) == 100 && b.turns == 1);
    // Down is nobody's business.
    b.Set(0.2f);
    CHECK(b.Percent() == 20 && b.turns == 1);
    CHECK(b.limit.Of(L"speakers") == 60 && b.limit.Of(L"display") == VolumeLimit::kNone);
}

TEST(WhatIsShownAsTheLimitIsNotAboveIt) {
    Bench b;
    b.limit.Set(L"speakers", 60);
    b.Set(0.604f);  // Windows shows 60
    CHECK(b.turns == 0);
    b.Set(0.606f);
    CHECK(b.turns == 1 && b.Percent() == 60);
}

TEST(AHundredPercentIsNoLimit) {
    Bench b;
    b.limit.Set(L"speakers", 60);
    b.limit.Set(L"speakers", 100);
    CHECK(!b.limit.Any() && !b.limit.Busy());
    b.Set(1.0f);
    CHECK(b.turns == 0);
    b.limit.Set(L"speakers", 1);
    CHECK(b.limit.Of(L"speakers") == VolumeLimit::kLeast);
}

TEST(AHeldVolumeKeyNeverGetsPastTheLimit) {
    Bench b;
    b.limit.Set(L"speakers", 60);
    b.Set(0.6f);
    // Windows repeats the key 30 times a second and goes up by 2 % each time.
    const double above = b.Insist([&] { b.Set(std::min(1.0f, b.Volume() + 0.02f)); }, 30, 60, 60);
    CHECK(above == 0 && b.overridden == 0);
    CHECK(b.Percent() == 60);
}

TEST(ASliderThatIsDraggedPastTheLimitIsHeldForAsLongAsThatTakes) {
    Bench b;
    b.limit.Set(L"speakers", 60);
    b.Set(0.6f);
    float to = 0.6f;
    const double above = b.Insist([&] { b.Set(to = std::min(1.0f, to + 0.02f)); }, 60, 1.5, 60);
    CHECK(above < 0.05 && b.overridden == 0);
    b.Pass(1);
    CHECK(b.Percent() == 60 && b.again == 0);
}

TEST(AProgramThatInsistsIsGivenUpOnAndTheLimitComesBackWhenItStops) {
    Bench b;
    b.limit.Set(L"speakers", 40);
    b.Set(0.4f);
    b.Insist([&] { b.Set(1.0f); }, 100, 10, 40);
    const int first = b.turns;
    CHECK(first < 200);  // some two seconds of it
    b.Insist([&] { b.Set(1.0f); }, 100, 60, 40);
    CHECK(b.turns - first <= 10);  // and then hardly any
    CHECK(b.overridden == 1);      // which is said once
    b.Pass(11);
    CHECK(b.Percent() == 40 && b.again == 0);
    // Much later everything is as at first.
    b.Pass(60);
    const int before = b.turns;
    b.Set(1.0f);
    CHECK(b.turns == before + 1 && b.Percent() == 40);
}

TEST(AProgramThatInsistsOnceInAWhileNeverGetsItsWay) {
    Bench b;
    b.limit.Set(L"speakers", 40);
    const double above = b.Insist([&] { b.Set(1.0f); }, 1, 600, 40);
    CHECK(above == 0 && b.overridden == 0 && b.turns == 600);
}

TEST(WhatTheDeviceMakesOfTheLimitIsGoodEnough) {
    Bench b;
    b.step = 0.05f;
    b.limit.Set(L"speakers", 63);
    b.Set(1.0f);
    CHECK(b.Percent() == 65 && b.turns == 1 && b.again == 0);
    b.Pass(0.1);
    b.Set(1.0f);
    CHECK(b.Percent() == 65 && b.turns == 2);
    b.Pass(0.1);
    b.limit.Set(L"speakers", 60);
    b.Look();
    CHECK(b.Percent() == 60);
}

TEST(ADeviceThatCannotBeSetIsAskedOnceForEachVolume) {
    Bench b;
    b.refuses = true;
    b.limit.Set(L"speakers", 40);
    b.Look();
    b.Pass(60);
    CHECK(b.turns == 1 && b.again == 0 && b.overridden == 0);
    b.Set(0.8f);
    b.Pass(60);
    CHECK(b.turns == 2);
}

TEST(ListsFromBeforeTheLastChangeSayNothing) {
    Bench b;
    b.limit.Set(L"speakers", 40);
    b.Volume() = 1.0f;
    const VolumeLimit::Step s = b.limit.Look(b.sounds, b.now);
    CHECK(s.changes.size() == 1 && s.changes[0].from == 1.0f);
    b.limit.Asked(s, 7);
    b.now += 1;
    CHECK(b.limit.Look(b.sounds, b.now).changes.empty());  // it is still on its way
    b.sounds.applied = 7;
    b.Volume() = 0.4f;
    CHECK(b.limit.Look(b.sounds, b.now).changes.empty());
}

TEST(WhileTheLimitIsMovedItGivesBackWhatItTook) {
    Bench b;
    b.Volume() = 0.9f;
    b.limit.SetTrying(true);
    for (const int percent : {80, 60, 30}) {
        b.limit.Set(L"speakers", percent);
        b.Look();
        b.Pass(0.1);
        CHECK(b.Percent() == percent);
    }
    b.limit.Set(L"speakers", 70);
    b.Look();
    CHECK(b.Percent() == 70);
    b.limit.Set(L"speakers", 100);
    CHECK(b.limit.Busy());  // there is something to give back
    b.Look();
    CHECK(b.Percent() == 90 && !b.limit.Busy());
}

TEST(WhatSomebodyHasSetSinceIsNotTakenBack) {
    Bench b;
    b.Volume() = 0.9f;
    b.limit.SetTrying(true);
    b.limit.Set(L"speakers", 60);
    b.Look();
    b.Set(0.3f);
    b.limit.Set(L"speakers", 100);
    b.Look();
    CHECK(b.Percent() == 30);
    // Nor what somebody turned up while the limit was there: that was not the limit's doing.
    b.limit.Set(L"speakers", 60);
    b.Look();
    b.Set(1.0f);
    CHECK(b.Percent() == 60);
    b.limit.Set(L"speakers", 100);
    b.Look();
    CHECK(b.Percent() == 60);
}

TEST(ALimitThatIsRaisedLaterGivesNothingBack) {
    Bench b;
    b.Volume() = 0.9f;
    b.limit.SetTrying(true);
    b.limit.Set(L"speakers", 60);
    b.Look();
    b.limit.SetTrying(false);
    b.limit.Set(L"speakers", 100);
    b.Look();
    CHECK(b.Percent() == 60 && !b.limit.Busy());
}

TEST(TheFirstLimitIsWhatTheDeviceIsSetToWithinReason) {
    CHECK(rules::FirstLimit(65) == 65);
    CHECK(rules::FirstLimit(10) == 50);
    CHECK(rules::FirstLimit(100) == 80);
}

TEST(ALimitIsFoundByTheNameOfItsDevice) {
    const audio::OutputDevice speakers{L"s", L"Speakers", L"Realtek(R) Audio", audio::DeviceForm::Speakers};
    const audio::OutputDevice one{L"1", L"Headphones", L"WH-1000XM5", audio::DeviceForm::Headphones};
    audio::OutputDevice two = one, three = one;
    two.id = L"2", two.adapter = L"2- WH-1000XM5";
    three.id = L"3", three.adapter = L"3- WH-1000XM5";
    const std::wstring name = L"WH-1000XM5";
    const auto of = [](const VolumeLimit& limit) {
        std::wstring all;
        for (const auto& [id, l] : limit.All()) all += id + L"=" + std::to_wstring(l.percent) + L" " + l.name + L"; ";
        return all;
    };

    VolumeLimit limit;
    limit.Set(L"1", 40);
    CHECK(!limit.Recognise({}) && !limit.Recognise({speakers, three}));  // nobody knows yet what it is called
    CHECK(limit.Recognise({speakers, one}) && of(limit) == L"1=40 WH-1000XM5; " && !limit.Recognise({speakers, one}));
    limit.Set(L"1", 45);  // keeps the name
    CHECK(!limit.Recognise({speakers}) && limit.Recognise({speakers, three}) && of(limit) == L"1=45 WH-1000XM5; 3=45 WH-1000XM5; ");

    // The same one and another of its name, each with a limit: each keeps its own, whoever is there.
    limit.Set(L"1", 60, name);
    CHECK(!limit.Recognise({one, three}) && !limit.Recognise({three}) && !limit.Recognise({one}));
    CHECK(limit.Of(L"1") == 60 && limit.Of(L"3") == 45);
    // Two on record and a third id: the stricter one counts.
    CHECK(limit.Recognise({speakers, two}) && limit.Of(L"2") == 45 && limit.Of(L"1") == 60 && limit.All().size() == 3);
    // Two that are called the same, and neither is the one: nobody can tell.
    VolumeLimit other;
    other.Set(L"old", 50, L"Focusrite USB Audio");
    CHECK(!other.Recognise({speakers, one, two}) && other.Of(L"old") == 50);
}

TEST(ALimitStaysWithTheIdItWasSetFor) {
    const audio::OutputDevice speakers{L"s", L"Speakers", L"Realtek(R) Audio", audio::DeviceForm::Speakers};
    const audio::OutputDevice one{L"1", L"Headphones", L"WH-1000XM5", audio::DeviceForm::Headphones};
    audio::OutputDevice two = one;
    two.id = L"2", two.adapter = L"2- WH-1000XM5";
    // Two of a kind, and the one with the limit goes away: the other one is called the same as long as it is alone. Then the
    // first one comes back, alone or beside the other.
    for (const audio::OutputList& after : {audio::OutputList{speakers, one}, audio::OutputList{speakers, one, two}}) {
        VolumeLimit limit;
        limit.Choose(L"1", 50, {speakers, one, two});
        CHECK(!limit.Recognise({speakers, one, two}) && limit.Of(L"2") == VolumeLimit::kNone);
        CHECK(limit.Recognise({speakers, two}) && limit.Of(L"1") == 50 && limit.Of(L"2") == 50);
        CHECK(!limit.Recognise({speakers}) && !limit.Recognise(after));
        CHECK(limit.Of(L"1") == 50 && limit.Of(L"2") == 50 && limit.All().size() == 2);
    }
}

TEST(WhatIsChosenLastCountsForEveryIdOfADevice) {
    const audio::OutputDevice speakers{L"s", L"Speakers", L"Realtek(R) Audio", audio::DeviceForm::Speakers};
    const auto phones = [](int id) {
        const std::wstring number = std::to_wstring(id);
        return audio::OutputDevice{number, L"Headphones", id == 1 ? L"WH-1000XM5" : number + L"- WH-1000XM5", audio::DeviceForm::Headphones};
    };
    VolumeLimit limit;
    limit.Choose(L"s", 90, {speakers, phones(1)});
    limit.Choose(L"1", 40, {speakers, phones(1)});
    // Another id again and again. The user takes the limit up, down and up in between.
    int last = 40;
    for (int id = 2; id <= 4; ++id) {
        const audio::OutputList now{speakers, phones(id)};
        CHECK(limit.Recognise(now) && limit.Of(std::to_wstring(id)) == last && limit.Of(L"1") == last);
        last = id % 2 ? 30 : 70;
        limit.Choose(std::to_wstring(id), last, now);
        for (int any = 1; any <= id; ++any) CHECK(limit.Of(std::to_wstring(any)) == last);
    }
    CHECK(limit.Recognise({speakers, phones(5)}) && limit.Of(L"5") == last && limit.Of(L"s") == 90);

    // One that is there has a limit of its own, whatever it is called on record.
    limit.Choose(L"5", 60, {speakers, phones(1), phones(5)});
    CHECK(limit.Of(L"1") == last && limit.Of(L"5") == 60 && limit.Of(L"4") == 60);

    // None is none for all of them, and nothing brings it back.
    limit.Choose(L"5", VolumeLimit::kNone, {speakers, phones(5)});
    CHECK(limit.All().size() == 1 && limit.Of(L"s") == 90);
    CHECK(!limit.Recognise({speakers, phones(5)}) && !limit.Recognise({speakers, phones(6)}) && !limit.Recognise({speakers, phones(1)}));
}
