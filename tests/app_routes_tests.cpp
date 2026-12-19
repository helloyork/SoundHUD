#include "audio/app_routes.h"

#include "audio/sessions.h"
#include "check.h"
#include "core/reach.h"

using namespace soundhud;

namespace {

constexpr wchar_t kId[] = L"{0.0.0.00000000}.{57ec7e67-4277-46ed-969b-46958b0b1210}";
constexpr wchar_t kName[] = LR"(\\?\SWD#MMDEVAPI#{0.0.0.00000000}.{57ec7e67-4277-46ed-969b-46958b0b1210}#{e6327cad-dcec-4949-ae8a-991e976a79d2})";

// What Windows would have been told: the roles and the name, for a process that does not exist.
struct Told {
    HRESULT answer = S_OK;
    std::vector<ERole> roles;
    std::wstring name = L"nothing";
    HRESULT Set(const std::wstring& path, const std::wstring& device) {
        return audio::SetRoute(7, path, device, [this](DWORD pid, ERole role, const std::wstring& n) {
            CHECK(pid == 7);
            roles.push_back(role);
            name = n;
            return answer;
        });
    }
};

struct Limited {
    explicit Limited(const std::wstring& folder) { audio::LimitSessionsTo(folder); }
    ~Limited() { audio::LimitSessionsTo(L""); }
};

}  // namespace

TEST(RoutesNameDevicesAsWindowsDoes) {
    CHECK(audio::RouteNameOf(kId) == kName);
    CHECK(audio::DeviceIdOf(kName) == kId);
    CHECK(audio::RouteNameOf(L"").empty() && audio::DeviceIdOf(L"").empty());
    // What is no device's name is none, and is not taken for one.
    CHECK(audio::DeviceIdOf(L"{0.0.0.00000000}.{57ec7e67-4277-46ed-969b-46958b0b1210}").empty());
    CHECK(audio::DeviceIdOf(LR"(\\?\SWD#MMDEVAPI#)").empty() && audio::DeviceIdOf(LR"(\\?\SWD#MMDEVAPI#x)").empty());
    // Devices have small letters in their ids, whoever wrote this down.
    CHECK(audio::DeviceIdOf(LR"(\\?\swd#mmdevapi#{0.0.0.00000000}.{57EC7E67-4277-46ED-969B-46958B0B1210}#{E6327CAD-DCEC-4949-AE8A-991E976A79D2})") == kId);
}

TEST(RoutesAreSetForTheRolesThatWindowsOwnMixerSets) {
    Told told;
    CHECK(told.Set(L"C:\\Apps\\player.exe", kId) == S_OK);
    CHECK(told.roles == (std::vector<ERole>{eConsole, eMultimedia}) && told.name == kName);
    CHECK(told.Set(L"C:\\Apps\\player.exe", L"") == S_OK && told.name.empty());
    Told refuses{E_ACCESSDENIED};
    CHECK(refuses.Set(L"C:\\Apps\\player.exe", kId) == E_ACCESSDENIED && refuses.roles.size() == 1);
}

TEST(RoutesOfACheckAreOnlyThoseOfItsOwnPrograms) {
    SetReach(Reach::OwnOnly);
    {
        Told told;
        CHECK(told.Set(L"C:\\Apps\\player.exe", kId) == E_ACCESSDENIED && told.roles.empty());
        const Limited limited(L"D:\\check");
        CHECK(told.Set(L"C:\\Apps\\player.exe", kId) == E_ACCESSDENIED && told.Set(L"", kId) == E_ACCESSDENIED);
        CHECK(told.Set(L"D:\\checks\\tone.exe", kId) == E_ACCESSDENIED && told.roles.empty());
        CHECK(told.Set(L"d:\\check\\tone.exe", kId) == S_OK && told.roles.size() == 2);
    }
    SetReach(Reach::Everything);
    // The folder holds for a tool that has no reach of its own too.
    const Limited limited(L"D:\\check\\");
    Told told;
    CHECK(told.Set(L"C:\\Apps\\player.exe", L"") == E_ACCESSDENIED && told.roles.empty());
}
