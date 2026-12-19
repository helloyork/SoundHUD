#include "audio/device_format.h"

#include <mmdeviceapi.h>
#include <ks.h>
#include <ksmedia.h>

#include "audio/policy_config.h"
#include "check.h"
#include "core/reach.h"

using namespace soundhud;
using audio::DeviceSettings;
using audio::SampleFormat;

namespace {

// "44100/16 48000/24in32"
std::wstring List(const std::vector<SampleFormat>& all) {
    std::wstring s;
    for (const SampleFormat& f : all)
        s += (s.empty() ? L"" : L" ") + std::to_wstring(f.rate) + L"/" + std::to_wstring(f.bits) + (f.room == f.bits ? L"" : L"in" + std::to_wstring(f.room));
    return s;
}

}  // namespace

TEST(FormatsAreThoseTheDeviceTakesTheLowestFirst) {
    CHECK(List(audio::FormatsTaken([](const SampleFormat&) { return false; }, 16)).empty());
    CHECK(audio::FormatsTaken([](const SampleFormat&) { return true; }, 16).size() == 18);
    const auto usb = [](const SampleFormat& f) { return f.rate <= 96000 && f.rate % 48000 == 0 && f.room == f.bits && f.bits != 32; };
    CHECK(List(audio::FormatsTaken(usb, 16)) == L"48000/16 48000/24 96000/16 96000/24");
}

TEST(FormatsWith24BitsGoInWhateverTheDriverWants) {
    const auto wide = [](const SampleFormat& f) { return f.rate == 44100 && f.room == 32; };
    CHECK(List(audio::FormatsTaken(wide, 16)) == L"44100/24in32 44100/32");
    CHECK(List(audio::FormatsTaken(wide, 24)) == L"44100/24in32 44100/32");
    // A driver that takes both gets what it has now.
    const auto both = [](const SampleFormat& f) { return f.rate == 44100 && f.bits == 24; };
    CHECK(List(audio::FormatsTaken(both, 32)) == L"44100/24in32" && List(audio::FormatsTaken(both, 24)) == L"44100/24");
    // To people they are one and the same.
    CHECK((SampleFormat{48000, 24, 32} == SampleFormat{48000, 24, 24}) && !(SampleFormat{48000, 24, 32} == SampleFormat{48000, 32, 32}));
}

TEST(FormatIsReadFromWhatWindowsKeeps) {
    DeviceSettings now;
    now.exclusive = false;
    const DeviceSettings wanted{{192000, 24, 32}, 6, KSAUDIO_SPEAKER_5POINT1, false};
    const WAVEFORMATEXTENSIBLE f = audio::MakeFormat(wanted);
    CHECK(f.Format.nBlockAlign == 24 && f.Format.nAvgBytesPerSec == 192000 * 24 && f.Format.cbSize == 22);
    CHECK(audio::ParseFormat(&f, sizeof(f), &now) && now == wanted && now.format.room == 32);
    // What Windows mixes in, for the same.
    const WAVEFORMATEXTENSIBLE mix = audio::MakeMixFormat(wanted);
    CHECK(mix.SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT && mix.Format.wBitsPerSample == 32 && mix.Format.nSamplesPerSec == 192000);
    CHECK(mix.Format.nChannels == 6 && mix.dwChannelMask == f.dwChannelMask && f.SubFormat == KSDATAFORMAT_SUBTYPE_PCM);

    WAVEFORMATEX plain{WAVE_FORMAT_PCM, 1, 44100, 88200, 2, 16, 0};
    CHECK(audio::ParseFormat(&plain, sizeof(plain), &now) && now.format == (SampleFormat{44100, 16, 16}) && now.channels == 1);
    CHECK(now.speakers == KSAUDIO_SPEAKER_MONO);
    CHECK(!audio::ParseFormat(&plain, 8, &now) && !audio::ParseFormat(nullptr, 0, &now));
    plain.nSamplesPerSec = 0;
    CHECK(!audio::ParseFormat(&plain, sizeof(plain), &now));
}

TEST(FormatAndExclusiveModeAreLeftAloneByACheck) {
    int calls = 0;
    const WAVEFORMATEXTENSIBLE f = audio::MakeFormat({{48000, 16, 16}, 2, 3});
    const auto format = [&] { return audio::SetEndpointFormat(L"made up", f, f, [&](PCWSTR) { return ++calls, S_OK; }); };
    const auto property = [&] { return audio::SetEndpointProperty(L"made up", {}, 1, [&](PCWSTR, DWORD) { return ++calls, S_OK; }); };
    SetReach(Reach::OwnOnly);
    CHECK(format() == E_ACCESSDENIED && property() == E_ACCESSDENIED && calls == 0);
    SetReach(Reach::Everything);
    CHECK(format() == S_OK && property() == S_OK && calls == 2);
}
