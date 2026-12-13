// Headphones that are pulled out, and everything else that takes a device away or makes another one the default.
#include <string>
#include <vector>

#include "check.h"
#include "rules/unplugged.h"

using namespace mixbar;
using audio::DeviceForm;
using audio::OutputDevice;
using audio::OutputList;
using rules::Unplugged;

namespace {

const OutputDevice kSpeakers{L"s", L"Speakers", L"Realtek(R) Audio", DeviceForm::Speakers};
const OutputDevice kPhones{L"h", L"Headphones", L"WH-1000XM5", DeviceForm::Headphones};
const OutputDevice kHeadset{L"g", L"Headset", L"Gaming Headset", DeviceForm::Headset};

OutputList List(std::vector<OutputDevice> devices, const std::wstring& current) {
    for (OutputDevice& d : devices) d.roles = d.id == current ? audio::kAllRoles : 0;
    return devices;
}

}  // namespace

TEST(HeadphonesThatGoWhileTheyAreTheDefaultAreUnplugged) {
    Unplugged u;
    CHECK(!u.Look(List({kPhones, kSpeakers}, L"h"), 10).gone);
    const Unplugged::Step step = u.Look(List({kSpeakers}, L"s"), 20);
    CHECK(step.gone && step.gone->id == L"h" && step.gone->adapter == L"WH-1000XM5");
    CHECK(!u.Look(List({kSpeakers}, L"s"), 21).gone);  // once
    // Plugged in again, nothing happens; and then they can be pulled out again.
    CHECK(!u.Look(List({kPhones, kSpeakers}, L"h"), 30).gone);
    CHECK(u.Look(List({kSpeakers}, L"s"), 40).gone);
}

TEST(WindowsMayTellOfTheNewDefaultFirstOrOfTheDeviceThatWent) {
    Unplugged u;
    u.Look(List({kHeadset, kSpeakers}, L"g"), 10);
    CHECK(!u.Look(List({kHeadset, kSpeakers}, L"s"), 20).gone);
    CHECK(u.Look(List({kSpeakers}, L"s"), 20.03).gone);
    Unplugged v;
    v.Look(List({kHeadset, kSpeakers}, L"g"), 10);
    CHECK(v.Look(List({kSpeakers}, L""), 20).gone);
    CHECK(!v.Look(List({kSpeakers}, L"s"), 20.03).gone);
}

TEST(WhoSwitchesAwayFromHeadphonesHasNotUnpluggedThem) {
    Unplugged u;
    u.Look(List({kPhones, kSpeakers}, L"h"), 10);
    CHECK(!u.Look(List({kPhones, kSpeakers}, L"s"), 20).gone);
    CHECK(!u.Look(List({kSpeakers}, L"s"), 60).gone);  // put away later
}

TEST(OnlyHeadphonesAndOnlyTheDefaultDeviceCount) {
    Unplugged u;
    u.Look(List({kPhones, kSpeakers}, L"s"), 10);
    CHECK(!u.Look(List({kSpeakers}, L"s"), 20).gone);
    u.Look(List({kPhones, kSpeakers}, L"s"), 30);
    CHECK(!u.Look(List({kPhones}, L"h"), 40).gone);  // the speakers went
    CHECK(u.Look(List({kSpeakers}, L"s"), 50).gone);
}

TEST(FromOneHeadphonesToTheOther) {
    Unplugged u;
    u.Look(List({kHeadset, kPhones}, L"h"), 10);
    u.Look(List({kHeadset, kPhones}, L"g"), 20);
    CHECK(!u.Look(List({kHeadset}, L"g"), 60).gone);
    CHECK(u.Look(List({kSpeakers}, L"s"), 70).gone);
}

TEST(TheAudioServiceMayStopForAMoment) {
    Unplugged u;
    u.Look(List({kPhones, kSpeakers}, L"h"), 10);
    const Unplugged::Step step = u.Look({}, 20);
    CHECK(!step.gone && step.again > 0);
    CHECK(!u.Look(List({kSpeakers}, L"s"), 20.5).gone);  // they come back one by one
    CHECK(!u.Look(List({kPhones, kSpeakers}, L"h"), 20.6).gone);
    CHECK(u.Look(List({kSpeakers}, L"s"), 30).gone);
}

TEST(TheOnlyDeviceThereWasMayBeUnpluggedToo) {
    Unplugged u;
    u.Look(List({kPhones}, L"h"), 10);
    const Unplugged::Step step = u.Look({}, 20);
    CHECK(!step.gone && step.again > 0);
    CHECK(u.Look({}, 20 + step.again).gone);
    CHECK(!u.Look({}, 30).gone);
}

TEST(WhatGoesAroundSleepIsNotUnplugged) {
    Unplugged u;
    u.Look(List({kPhones, kSpeakers}, L"h"), 10);
    u.FallingAsleep();
    CHECK(!u.Look(List({kSpeakers}, L"s"), 20).gone);
    u.Woke(20.5);
    CHECK(!u.Look(List({kPhones, kSpeakers}, L"h"), 23).gone);
    CHECK(!u.Look(List({kSpeakers}, L"s"), 24).gone);  // not settled yet
    CHECK(!u.Look(List({kPhones, kSpeakers}, L"h"), 26).gone);
    CHECK(u.Look(List({kSpeakers}, L"s"), 40).gone);
    // It wakes, and only then the device goes.
    u.Look(List({kPhones, kSpeakers}, L"h"), 50);
    u.FallingAsleep();
    u.Woke(60);
    CHECK(!u.Look(List({kSpeakers}, L"s"), 60.2).gone);
}
