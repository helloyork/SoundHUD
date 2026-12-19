// A SoundHUD that runs for a check changes nothing that somebody is listening to. Everything it could change is made up
// here: no test asks Windows to change a device, a volume or a player.
#include <windows.h>
#include <audioclient.h>
#include <wrl/implements.h>

#include <string>
#include <vector>

#include "audio/devices.h"
#include "audio/master_volume.h"
#include "audio/policy_config.h"
#include "audio/sessions.h"
#include "check.h"
#include "core/reach.h"
#include "fake_volume.h"

using namespace soundhud;
using Microsoft::WRL::ComPtr;

namespace {

// As a SoundHUD started like this, for the length of a test.
struct StartedWith {
    explicit StartedWith(const std::vector<std::wstring>& args) {
        SetReach(ReachFor(args));
        if (!args.empty()) LimitMicrophonesTo(MicrophonesIn(args));
    }
    ~StartedWith() {
        SetReach(Reach::Everything);
        LimitMicrophonesTo(std::nullopt);
    }
};

class FakeSession : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, ISimpleAudioVolume> {
public:
    int calls = 0;
    float volume = 1;
    bool muted = false;

    STDMETHODIMP SetMasterVolume(float to, LPCGUID) override { return ++calls, volume = to, S_OK; }
    STDMETHODIMP GetMasterVolume(float* out) override { return *out = volume, S_OK; }
    STDMETHODIMP SetMute(const BOOL to, LPCGUID) override { return ++calls, muted = to != FALSE, S_OK; }
    STDMETHODIMP GetMute(BOOL* out) override { return *out = muted, S_OK; }
};

// How often Windows would have been asked to switch to a device that does not exist.
int Switches() {
    int calls = 0;
    const HRESULT hr = audio::SetDefaultEndpoint(L"made up", eConsole, [&](PCWSTR id, ERole role) {
        CHECK(id == std::wstring(L"made up") && role == eConsole);
        return ++calls, S_OK;
    });
    CHECK(hr == (calls ? S_OK : E_ACCESSDENIED));
    return calls;
}

}  // namespace

TEST(ReachAnyArgumentMakesItACheck) {
    CHECK(ReachFor({}) == Reach::Everything);  // the user's
    CHECK(ReachFor({L"--data", L"D:\\x"}) == Reach::OwnOnly);
    CHECK(ReachFor({L"--data"}) == Reach::OwnOnly);  // the folder was forgotten, so it has the user's settings
    CHECK(ReachFor({L"--dta", L"D:\\x"}) == Reach::OwnOnly);
    CHECK(ReachFor({L""}) == Reach::OwnOnly);
    CHECK(ReachFor({L"--sessions-under", L"D:\\x"}) == Reach::OwnOnly);
    CHECK(ReachFor({L"--data", L"D:\\x", L"--change-sound"}) == Reach::Everything);  // on a virtual machine
    CHECK(ReachFor({L"--change-sound", L"--data", L"D:\\x", L"--sessions-under", L"D:\\y"}) == Reach::OwnOnly);
}

TEST(ReachOfACheckLeavesTheOutputDevice) {
    CHECK(Switches() == 1);
    {
        const StartedWith check({L"--data", L"D:\\x"});
        CHECK(Switches() == 0);
    }
    {
        const StartedWith check({L"--sessions-under", L"D:\\x", L"--change-sound"});
        CHECK(Switches() == 0);
    }
    const StartedWith machine({L"--data", L"D:\\x", L"--change-sound"});
    CHECK(Switches() == 1);
}

TEST(ReachOfACheckLeavesTheMasterVolume) {
    const ComPtr<FakeVolume> device = Microsoft::WRL::Make<FakeVolume>();
    audio::MasterVolume volume([device] { return audio::VolumeEndpoint{device, L"Fake"}; });
    {
        const StartedWith check({L"--data", L"D:\\x"});
        CHECK(volume.Acquire() && volume.Percent() == 50);  // it can still be read
        CHECK(!volume.Step(1) && !volume.Step(-200) && !volume.Set(70) && !volume.SetMuted(true));
        CHECK(device->level == 0.5f && !device->muted);
        device->muted = true;
        CHECK(!volume.Step(1) && !volume.SetMuted(false));  // turning it up would unmute
        CHECK(device->level == 0.5f && device->muted);
    }
    CHECK(volume.Step(1) && volume.Percent() == 51 && !volume.Muted());
}

TEST(ReachOfACheckIsItsOwnPrograms) {
    const ComPtr<FakeSession> session = Microsoft::WRL::Make<FakeSession>();
    audio::Change change;
    change.volume = 0.25f;
    change.muted = true;
    {
        const StartedWith check({L"--data", L"D:\\x"});
        CHECK(audio::ChangeSession(*session.Get(), change, L"somebody's", false) == E_ACCESSDENIED);
        CHECK(session->calls == 0 && session->volume == 1 && !session->muted);
        // With --sessions-under there are no others.
        CHECK(audio::ChangeSession(*session.Get(), change, L"tone", true) == S_OK);
        CHECK(session->calls == 2 && session->volume == 0.25f && session->muted);
    }
    CHECK(audio::ChangeSession(*session.Get(), change, L"somebody's", false) == S_OK && session->calls == 4);
}

TEST(ReachOfACheckIsItsOwnPlayers) {
    CHECK(MayCommandPlayer(L"Spotify.exe") && KnowsPlayer(L"Spotify.exe"));
    const StartedWith check({L"--data", L"D:\\x"});
    for (const wchar_t* id : {L"Spotify.exe", L"MSEdge", L"", L"soundhud.exe", L"Other.SoundHUD.Test.A"}) CHECK(!MayCommandPlayer(id) && !KnowsPlayer(id));
    CHECK(MayCommandPlayer(L"SoundHUD.Test.Overlay") && KnowsPlayer(L"SoundHUD.Test.Overlay"));
}

TEST(ReachOfACheckIsTheMicrophoneItWasGiven) {
    CHECK(KnowsAllMicrophones() && KnowsMicrophone(L"anybody's") && MayChangeMicrophone(L"anybody's", L"the mute") && MayChangeDefaultMicrophone());
    {
        const StartedWith check({L"--data", L"D:\\x"});  // none
        CHECK(!KnowsAllMicrophones() && !KnowsMicrophone(L"anybody's") && !KnowsMicrophone(L"") && !MayChangeMicrophone(L"anybody's", L"the mute"));
    }
    {
        const StartedWith check({L"--microphone", L"virtual", L"--data", L"D:\\x"});
        CHECK(KnowsMicrophone(L"virtual") && MayChangeMicrophone(L"virtual", L"the mute"));
        CHECK(!KnowsMicrophone(L"anybody's") && !KnowsMicrophone(L"virt") && !MayChangeMicrophone(L"anybody's", L"the mute"));
        CHECK(!MayChangeDefaultMicrophone());
    }
    {
        // A check that may change the sound of a virtual machine still has to name the microphones.
        const StartedWith machine({L"--change-sound", L"--microphone", L"one", L"--microphone", L"two"});
        CHECK(KnowsMicrophone(L"one") && KnowsMicrophone(L"two") && !KnowsMicrophone(L"three") && !KnowsAllMicrophones());
        CHECK(MayChangeDefaultMicrophone());
    }
    {
        SetReach(Reach::OwnOnly);  // and nobody has said which microphones there are
        CHECK(!KnowsMicrophone(L"anybody's") && !KnowsAllMicrophones());
        SetReach(Reach::Everything);
    }
    CHECK((MicrophonesIn({L"--microphone"}).empty() && MicrophonesIn({L"--microphone", L""}).empty()));
}

TEST(ReachOfACheckLeavesTheDefaultMicrophoneAndOthersLevels) {
    int calls = 0;
    const auto call = [&](PCWSTR, ERole) { return ++calls, S_OK; };
    const ComPtr<FakeVolume> device = Microsoft::WRL::Make<FakeVolume>();
    audio::InputVolume volume([device] { return audio::VolumeEndpoint{device, L"Fake", audio::DeviceForm::Microphone, L"", L"theirs"}; });
    {
        const StartedWith check({L"--microphone", L"virtual"});
        CHECK(audio::SetDefaultRecordingEndpoint(L"virtual", eConsole, call) == E_ACCESSDENIED && calls == 0);
        CHECK(volume.Acquire() && !volume.Set(70) && !volume.SetMuted(true) && device->level == 0.5f && !device->muted);
    }
    {
        const StartedWith check({L"--microphone", L"theirs"});
        CHECK(volume.Set(70) && volume.SetMuted(true) && volume.Percent() == 70 && device->muted);
    }
    CHECK(audio::SetDefaultRecordingEndpoint(L"virtual", eConsole, call) == S_OK && calls == 1);
}

TEST(ReachMakesTheMicrophoneOfACheckTheDefaultOne) {
    const auto two = [](unsigned a, unsigned b) {
        audio::InputList list = {{L"a", L"a"}, {L"b", L"b"}};
        list[0].roles = a, list[1].roles = b;
        audio::StandIn(list);
        return std::vector{list[0].roles, list[1].roles};
    };
    using namespace audio;
    using Roles = std::vector<unsigned>;
    CHECK((two(0, 0) == Roles{0, 0}));  // the user's SoundHUD: there is none, and it says so
    const StartedWith check({L"--microphone", L"a", L"--microphone", L"b"});
    CHECK((two(0, 0) == Roles{kAllRoles, 0}));
    CHECK((two(0, kCommunications) == Roles{kConsole | kMultimedia, kCommunications}));
    CHECK((two(0, kAllRoles) == Roles{0, kAllRoles}));
    InputList none;
    StandIn(none);
    CHECK(none.empty());
}
