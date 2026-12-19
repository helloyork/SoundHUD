// Headphones that are pulled out, and everything else that takes a device away or makes another one the default.
#include <string>
#include <vector>

#include "check.h"
#include "rules/unplugged.h"

using namespace soundhud;
using audio::DeviceForm;
using audio::OutputDevice;
using audio::OutputList;
using rules::Unplugged;

namespace {

const OutputDevice kSpeakers{L"s", L"Speakers", L"Realtek(R) Audio", DeviceForm::Speakers};
const OutputDevice kPhones{L"h", L"Headphones", L"WH-1000XM5", DeviceForm::Headphones};
const OutputDevice kHeadset{L"g", L"Headset", L"Gaming Headset", DeviceForm::Headset};

OutputDevice By(const std::wstring& bus, DeviceForm form = DeviceForm::Speakers) { return {L"b", L"Speakers", L"Something", form, 0, bus}; }

// It was the default device and is not there any more, while the speakers still are.
bool PausesWhenItGoes(const OutputDevice& device) {
    Unplugged u;
    u.Look({[&] { OutputDevice d = device; d.roles = audio::kAllRoles; return d; }(), kSpeakers}, 10);
    OutputDevice speakers = kSpeakers;
    speakers.roles = audio::kAllRoles;
    const bool gone = u.Look({speakers}, 20).gone.has_value();
    CHECK(gone == rules::CanBeUnplugged(device));
    return gone;
}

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

TEST(HeadphonesCountWhateverTheyAreConnectedBy) {
    for (const wchar_t* bus : {L"", L"HDAUDIO", L"INTELAUDIO", L"USB", L"BTHENUM", L"ROOT"})
        CHECK(PausesWhenItGoes(By(bus, DeviceForm::Headphones)) && PausesWhenItGoes(By(bus, DeviceForm::Headset)));
}

TEST(WhatIsConnectedByUsbOrBluetoothCountsWhateverItSaysItIs) {
    for (const wchar_t* bus : {L"USB", L"usb", L"BTHENUM", L"BTHHFENUM", L"BTHLE", L"BTHLEDevice"})
        for (const DeviceForm form : {DeviceForm::Speakers, DeviceForm::Digital, DeviceForm::Other}) CHECK(PausesWhenItGoes(By(bus, form)));
}

TEST(WhatIsBuiltInAndVirtualDevicesDoNotCount) {
    for (const wchar_t* bus : {L"", L"HDAUDIO", L"INTELAUDIO", L"PCI", L"ROOT", L"SWD", L"USBSTOR"})
        for (const DeviceForm form : {DeviceForm::Speakers, DeviceForm::Digital, DeviceForm::Other}) CHECK(!PausesWhenItGoes(By(bus, form)));
}

TEST(ADisplayThatGoesToSleepPausesNothing) {
    // By a cable to the graphics card, and by USB as with a docking station.
    CHECK(!PausesWhenItGoes(By(L"HDAUDIO", DeviceForm::Display)) && !PausesWhenItGoes(By(L"USB", DeviceForm::Display)));
    // The music was on the display, and Windows goes on with a headset that says it is a speaker; that one counts again.
    Unplugged u;
    const OutputDevice headset{L"g", L"Speakers", L"Gaming Headset", DeviceForm::Speakers, 0, L"USB"};
    const OutputDevice display{L"d", L"Display", L"Display Audio", DeviceForm::Display, 0, L"HDAUDIO"};
    CHECK(!u.Look(List({display, headset, kSpeakers}, L"d"), 10).gone);
    CHECK(!u.Look(List({headset, kSpeakers}, L"g"), 20).gone);
    CHECK(!u.Look(List({display, headset, kSpeakers}, L"g"), 30).gone);
    CHECK(!u.Look(List({headset, kSpeakers}, L"g"), 40).gone);  // asleep again, while the music is on the headset
    CHECK(u.Look(List({kSpeakers}, L"s"), 50).gone->id == L"g");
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
