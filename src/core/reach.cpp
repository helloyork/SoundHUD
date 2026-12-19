#include "core/reach.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <optional>

#include "core/log.h"

namespace soundhud {

namespace {

constexpr wchar_t kTestPlayers[] = L"SoundHUD.Test.";

std::atomic<Reach> g_reach = Reach::Everything;

std::mutex g_lock;
std::optional<std::vector<std::wstring>> g_microphones;  // under the lock; nothing: no limit but what Reach says

bool Refuse(const std::wstring& what) {
    Log(L"refused to change %ls: this SoundHUD runs for a check", what.c_str());
    return false;
}

}  // namespace

Reach ReachFor(const std::vector<std::wstring>& args) {
    const auto has = [&](const wchar_t* name) { return std::find(args.begin(), args.end(), name) != args.end(); };
    return args.empty() || (has(L"--change-sound") && !has(L"--sessions-under")) ? Reach::Everything : Reach::OwnOnly;
}

void SetReach(Reach reach) { g_reach = reach; }
Reach CurrentReach() { return g_reach; }

bool MayChangeOutput(const wchar_t* what) { return g_reach == Reach::Everything || Refuse(what); }

std::vector<std::wstring> MicrophonesIn(const std::vector<std::wstring>& args) {
    std::vector<std::wstring> ids;
    for (size_t i = 0; i + 1 < args.size(); ++i)
        if (args[i] == L"--microphone" && !args[i + 1].empty()) ids.push_back(args[i + 1]);
    return ids;
}

void LimitMicrophonesTo(std::optional<std::vector<std::wstring>> ids) {
    std::lock_guard<std::mutex> hold(g_lock);
    g_microphones = std::move(ids);
}

bool KnowsAllMicrophones() {
    std::lock_guard<std::mutex> hold(g_lock);
    return !g_microphones && g_reach == Reach::Everything;
}

bool KnowsMicrophone(const std::wstring& id) {
    std::lock_guard<std::mutex> hold(g_lock);
    if (!g_microphones) return g_reach == Reach::Everything;
    return std::find(g_microphones->begin(), g_microphones->end(), id) != g_microphones->end();
}

bool MayOpenMicrophone(const std::wstring& id) {
    if (KnowsMicrophone(id)) return true;
    Log(L"refused to listen to the microphone %ls: this SoundHUD runs for a check", id.c_str());
    return false;
}

bool MayChangeMicrophone(const std::wstring& id, const wchar_t* what) {
    return KnowsMicrophone(id) || Refuse(std::wstring(what) + L" of the microphone " + id);
}

bool MayChangeDefaultMicrophone() { return g_reach == Reach::Everything || Refuse(L"the default microphone"); }

bool MayChangeProgram(const std::wstring& name, bool limited) {
    return g_reach == Reach::Everything || limited || Refuse(L"the sound of " + name);
}

bool KnowsPlayer(const std::wstring& id) { return g_reach == Reach::Everything || id.starts_with(kTestPlayers); }
bool MayCommandPlayer(const std::wstring& id) { return KnowsPlayer(id) || Refuse(L"what " + id + L" plays"); }

bool MayUseClipboard() {
    if (g_reach == Reach::Everything) return true;
    Log(L"refused to use the clipboard: this SoundHUD runs for a check");
    return false;
}
bool MayChangeNotifications() { return g_reach == Reach::Everything || Refuse(L"the sounds of notifications"); }

}  // namespace soundhud
