#include "features/ab_groups.h"

#include "rules/program_id.h"

namespace mixbar {

namespace {

constexpr wchar_t kSystem[] = L"system";  // audio::Program::key of the system sounds
constexpr const wchar_t* kLists[] = {L"a", L"b"};

// Empty for what cannot be known again. A process whose file nobody may know has a key of its number only.
std::wstring KeyOf(const std::wstring& program) {
    return program == kSystem ? program : program.find(L'\\') == std::wstring::npos ? L"" : rules::WithoutVersions(program);
}
std::wstring KeyOf(const AbApp& app) { return app.system ? kSystem : KeyOf(app.path); }

}  // namespace

AbGroups AbGroups::Read(const json::Value& ab) {
    AbGroups out;
    for (const AbGroup group : {AbGroup::A, AbGroup::B})
        for (const json::Value& v : ab[kLists[static_cast<size_t>(group)]].Items()) {
            const AbApp app{v[L"name"].AsString(), v[L"path"].AsString(), v[L"system"].AsBool()};
            if (const std::wstring key = KeyOf(app); !key.empty() && !out.by_.count(key)) out.Put(app, group);
        }
    return out;
}

void AbGroups::Write(json::Value* ab) const {
    for (size_t i = 0; i < 2; ++i) {
        json::Value list = json::Value::Array();
        for (const AbApp& app : apps_[i]) {
            json::Value v = json::Value::Object();
            v.Set(L"name", app.name);
            if (app.system) v.Set(L"system", true);
            else v.Set(L"path", app.path);
            list.Append(std::move(v));
        }
        ab->Set(kLists[i], std::move(list));
    }
}

std::optional<AbGroup> AbGroups::Of(const std::wstring& program) const {
    if (by_.empty()) return std::nullopt;
    const auto it = by_.find(KeyOf(program));
    return it == by_.end() ? std::nullopt : std::optional(it->second);
}

bool AbGroups::Put(const AbApp& app, std::optional<AbGroup> group) {
    const std::wstring key = KeyOf(app);
    if (key.empty()) return false;
    const auto it = by_.find(key);
    if (it == by_.end() ? !group : group == it->second) return false;
    if (it != by_.end()) {
        std::erase_if(apps_[static_cast<size_t>(it->second)], [&](const AbApp& a) { return KeyOf(a) == key; });
        by_.erase(it);
    }
    if (group) {
        apps_[static_cast<size_t>(*group)].push_back(app);
        by_[key] = *group;
    }
    return true;
}

AbApp AppOf(const audio::Program& p) { return {p.name, p.system ? L"" : p.path, p.system}; }

bool CanBeInAGroup(const audio::Program& p) { return !KeyOf(AppOf(p)).empty(); }

}  // namespace mixbar
