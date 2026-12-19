// Runs every TEST, or only those whose name contains the first argument.
//
// Each test begins in Chinese: most of them were written when SoundHUD spoke nothing else, and compare what it says with
// Chinese text. Those about English say so with a SpeakingIn of their own.
//
// Many tests keep files in the temporary folder, under names that are always the same. So each run has a temporary folder of
// its own: two runs at once, from two checkouts for instance, would take each other's files away.
#include <windows.h>

#include <cstring>
#include <filesystem>
#include <string>

#include "check.h"
#include "core/language.h"

namespace {

struct OwnTemporaryFolder {
    std::filesystem::path path = std::filesystem::temp_directory_path() / (L"soundhud-tests-" + std::to_wstring(GetCurrentProcessId()));

    OwnTemporaryFolder() {
        std::error_code failed;
        std::filesystem::remove_all(path, failed);  // of an earlier process with this number, which crashed
        std::filesystem::create_directories(path);
        SetEnvironmentVariableW(L"TMP", path.c_str());  // what GetTempPath goes by
        SetEnvironmentVariableW(L"TEMP", path.c_str());
    }
    ~OwnTemporaryFolder() {
        std::error_code failed;
        std::filesystem::remove_all(path, failed);
    }
};

}  // namespace

int main(int argc, char** argv) {
    const OwnTemporaryFolder folder;
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0, failed = 0;
    for (const check::Case& c : check::Cases()) {
        if (filter && !std::strstr(c.name, filter)) continue;
        const int before = check::Failures();
        soundhud::SetLanguage(soundhud::Language::Chinese);
        c.run();
        ++run;
        const bool ok = check::Failures() == before;
        if (!ok) ++failed;
        std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", c.name);
        std::fflush(stdout);  // after a crash, the test that crashed is the one after the last one here
    }
    std::printf("%d tests, %d failed\n", run, failed);
    return failed ? 1 : 0;
}
