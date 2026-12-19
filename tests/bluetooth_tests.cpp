#include "audio/bluetooth.h"

#include "check.h"

using namespace soundhud::audio;

namespace {

constexpr wchar_t kWorn[] = L"{11111111-1111-1111-1111-111111111111}", kOther[] = L"{22222222-2222-2222-2222-222222222222}";

Device Make(const wchar_t* id, const wchar_t* bus, DeviceForm form, unsigned roles = 0) {
    Device d{id, id, L"WH-1000XM5", form, roles};
    d.bus = bus;
    return d;
}
// A headset with one output, and what that is mixed in. Windows has a Headset for everybody as well.
soundhud::audio::Headset Worn(MixFormat mix) { return {{{L"out", mix}}, {L"in"}}; }
Recorder Records(const wchar_t* key, const wchar_t* device) { return {key, key, key, 1, {device}}; }

const Device kOwn = Make(L"in", L"BTHENUM", DeviceForm::Headset, kAllRoles);
const Device kBuiltIn = Make(L"mic", L"HDAUDIO", DeviceForm::Microphone);

}  // namespace

TEST(ACallIsToldByWhatTheDeviceIsMixedIn) {
    for (const MixFormat& call : {MixFormat{8000, 1}, {16000, 1}, {16000, 2}, {32000, 1}}) CHECK(IsCallFormat(call));
    for (const MixFormat& music : {MixFormat{44100, 2}, {48000, 2}, {32000, 2}, {48000, 1}, {24000, 2}}) CHECK(!IsCallFormat(music));
    CHECK(!IsCallFormat({}));  // Windows does not say
}

TEST(AHeadsetIsTwoBluetoothDevicesInOneContainer) {
    const Device out = Make(L"out", L"BTHENUM", DeviceForm::Headphones), in = Make(L"in", L"BTHHFENUM", DeviceForm::Headset);
    const HeadsetList one = HeadsetsAmong({{out, kWorn}}, {{in, kWorn}});
    CHECK(one.size() == 1 && one[0].outputs.size() == 1 && one[0].outputs[0].id == L"out" && one[0].inputs == std::vector<std::wstring>{L"in"});
    // The same name is no reason, and neither is it that both are Bluetooth.
    CHECK(HeadsetsAmong({{out, kWorn}}, {{in, kOther}}).empty());
    CHECK(HeadsetsAmong({{out, L""}}, {{in, L""}}).empty());  // both are a part of the computer
    // By wire it is never in the format of a call because of its microphone.
    CHECK(HeadsetsAmong({{Make(L"out", L"USB", DeviceForm::Headphones), kWorn}}, {{Make(L"in", L"USB", DeviceForm::Headset), kWorn}}).empty());
    // Headphones without a microphone, and a microphone without headphones.
    CHECK(HeadsetsAmong({{out, kWorn}}, {}).empty() && HeadsetsAmong({}, {{in, kWorn}}).empty());
    // Where the computer's sound chip does the Bluetooth, the connection is called after that.
    CHECK(HeadsetsAmong({{Make(L"out", L"INTELAUDIO", DeviceForm::Headset), kWorn}}, {{Make(L"in", L"INTELAUDIO", DeviceForm::Headset), kWorn}}).size() == 1);
    CHECK(HeadsetsAmong({{Make(L"out", L"HDAUDIO", DeviceForm::Display), kWorn}}, {{in, kWorn}}).empty());
}

TEST(TwoHeadsetsAreKeptApart) {
    const HeadsetList two = HeadsetsAmong(
        {{Make(L"out", L"BTHENUM", DeviceForm::Headphones), kWorn}, {Make(L"call", L"BTHHFENUM", DeviceForm::Headset), kWorn}, {Make(L"out2", L"BTHENUM", DeviceForm::Headset), kOther}},
        {{Make(L"in2", L"BTHENUM", DeviceForm::Headset), kOther}, {Make(L"in", L"BTHENUM", DeviceForm::Headset), kWorn}});
    CHECK(two.size() == 2 && two[0].outputs.size() == 2 && two[0].inputs[0] == L"in" && two[1].outputs[0].id == L"out2" && two[1].inputs[0] == L"in2");

    // Only the one whose microphone is open has come down, and the other one is not offered in its place.
    HeadsetList mixed = {{{{L"out", {16000, 1}}}, {L"in"}}, {{{L"out2", {48000, 2}}}, {L"in2"}}};
    const InputList inputs = {kOwn, Make(L"in2", L"BTHENUM", DeviceForm::Headset)};
    const auto calls = CallQualityAmong(mixed, inputs, {Records(L"chat", L"in")}, {L"out", L"out2"});
    CHECK(calls.size() == 1 && calls[0].output == L"out" && calls[0].input == L"in" && calls[0].instead.empty());
}

TEST(AnAppThatHoldsTheMicrophoneOfAClassicHeadsetIsNamed) {
    const InputList inputs = {kOwn, kBuiltIn};
    const auto calls = CallQualityAmong({Worn({16000, 1})}, inputs, {Records(L"chat", L"in"), Records(L"game", L"mic")}, {});
    CHECK(calls == (std::vector<CallQuality>{{L"out", L"in", {L"chat"}, L"mic"}}));
}

TEST(AHeadsetThatKeepsItsFormatIsLeftAlone) {
    // LE Audio, and a driver that does both at once: the microphone is open, and nothing has become worse.
    for (const MixFormat& mix : {MixFormat{32000, 2}, {48000, 2}, {}})
        CHECK(CallQualityAmong({Worn(mix)}, {kOwn, kBuiltIn}, {Records(L"chat", L"in")}, {L"out"}).empty());
}

TEST(WhenTheAppHasGoneTheHeadsetIsStillInACallUntilItsFormatComesBack) {
    const InputList inputs = {kOwn, kBuiltIn};
    // Something is heard like that, and there is nobody to name and nothing to offer.
    CHECK(CallQualityAmong({Worn({16000, 1})}, inputs, {}, {L"out"}) == (std::vector<CallQuality>{{L"out", L"in", {}, L""}}));
    CHECK(CallQualityAmong({Worn({48000, 2})}, inputs, {}, {L"out"}).empty());
    // The device for calls of Windows 10, which is always like that: nobody hears it.
    CHECK(CallQualityAmong({Worn({16000, 1})}, inputs, {}, {L"mic"}).empty());
}

TEST(WindowsTenHasTwoOutputsAndOnlyTheOneForCallsIsInACall) {
    const soundhud::audio::Headset two{{{L"out", {48000, 2}}, {L"call", {16000, 1}}}, {L"in"}};
    const auto calls = CallQualityAmong({two}, {kOwn, kBuiltIn}, {Records(L"chat", L"in")}, {L"out", L"call"});
    CHECK(calls.size() == 1 && calls[0].output == L"call" && calls[0].holders.size() == 1);
}

TEST(TheMicrophoneOfferedInsteadIsOneThatWouldHelp) {
    const auto instead = [](const InputList& inputs) {
        const auto calls = CallQualityAmong({Worn({16000, 1})}, inputs, {Records(L"chat", L"in")}, {});
        return calls.size() == 1 ? calls[0].instead : L"nothing is wrong";
    };
    const Device plain = Make(L"in", L"BTHENUM", DeviceForm::Headset);
    CHECK(instead({kOwn}).empty());  // there is no other
    CHECK(instead({kOwn, Make(L"bt", L"BTHENUM", DeviceForm::Headset), Make(L"line", L"HDAUDIO", DeviceForm::LineIn)}).empty());
    CHECK(instead({kOwn, kBuiltIn, Make(L"usb", L"USB", DeviceForm::Microphone)}) == L"mic");  // the first
    // A virtual cable comes first by its name, and nobody speaks into it. One that the user has made the default is another matter.
    const Device cable = Make(L"cable", L"ROOT", DeviceForm::Microphone);
    CHECK(instead({kOwn, cable, kBuiltIn}) == L"mic");
    CHECK(instead({kOwn, cable}).empty());
    Device chosen = cable;
    chosen.roles = kConsole | kMultimedia;
    CHECK(instead({Make(L"in", L"BTHENUM", DeviceForm::Headset, kCommunications), chosen, kBuiltIn}) == L"cable");
    // The headset is only for calls, and something else is the default already: that one, wherever it is in the list.
    Device current = Make(L"usb", L"USB", DeviceForm::Microphone, kConsole | kMultimedia);
    CHECK(instead({Make(L"in", L"BTHENUM", DeviceForm::Headset, kCommunications), kBuiltIn, current}) == L"usb");
    // It is the default for everything, so the app has chosen the headset itself: nothing to press would change that.
    current.roles = kAllRoles;
    CHECK(instead({plain, kBuiltIn, current}).empty());
}
