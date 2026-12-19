// Media players made up for a test. They do what they are told when the test says so.
#pragma once

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "features/media.h"

class FakePlayers : public soundhud::PlayerSystem {
public:
    using State = soundhud::media::State;

    struct Sent {
        std::optional<soundhud::media::PlayerRef> player;  // none: the chosen one
        soundhud::media::Command command;
        soundhud::media::Milliseconds position;
        Done done;
    };
    std::vector<Sent> sent;
    std::map<std::wstring, std::wstring> names;     // of programs, by id
    std::map<std::wstring, std::wstring> programs;  // and where their icons are; the others have none

    // What the players are doing now; those who are subscribed hear of it.
    void Set(State state) {
        state.known = true;
        state_ = std::move(state);
        Tell();
    }
    void Tell() {
        if (!state_.known) return;
        std::erase_if(subscribers_, [](const auto& s) { return s.second.expired(); });
        const auto all = subscribers_;
        for (const auto& [detail, weak] : all)
            if (const auto s = weak.lock()) (*s)(state_);
    }
    size_t Subscribers() const {
        return std::count_if(subscribers_.begin(), subscribers_.end(), [](const auto& s) { return !s.second.expired(); });
    }
    bool CoversWanted() const {
        return std::any_of(subscribers_.begin(), subscribers_.end(), [](const auto& s) {
            return s.first == soundhud::media::Detail::Covers && !s.second.expired();
        });
    }

    std::shared_ptr<void> Subscribe(soundhud::media::Detail detail, std::function<void(const State&)> changed) override {
        auto subscriber = std::make_shared<std::function<void(const State&)>>(std::move(changed));
        subscribers_.emplace_back(detail, subscriber);
        return subscriber;  // the first state comes with the next Set or Tell, as it comes later in the real one
    }
    const State& Now() const override {
        static const State unknown;
        return Subscribers() ? state_ : unknown;
    }
    void Choose(const std::wstring& id) override { chosen_ = id; }
    const std::wstring& Chosen() const override { return chosen_; }
    void Send(const soundhud::media::PlayerRef* player, soundhud::media::Command command, soundhud::media::Milliseconds position,
              Done done) override {
        sent.push_back({player ? std::optional(*player) : std::nullopt, command, position, std::move(done)});
    }
    void FindName(const std::wstring& id, std::function<void(const std::wstring&)> found) override {
        asked.emplace_back(id, std::move(found));
    }
    void FindProgram(const std::wstring& id, std::function<void(const std::wstring&)> found) override { found(programs[id]); }
    std::vector<std::pair<std::wstring, std::function<void(const std::wstring&)>>> asked;
    // Answers the questions for names.
    void AnswerNames() {
        std::vector<std::pair<std::wstring, std::function<void(const std::wstring&)>>> all;
        all.swap(asked);
        for (const auto& [id, found] : all) found(names.count(id) ? names[id] : id);
    }

private:
    State state_;
    std::wstring chosen_;
    std::vector<std::pair<soundhud::media::Detail, std::weak_ptr<std::function<void(const State&)>>>> subscribers_;
};
