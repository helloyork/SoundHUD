// A clipboard made up for tests, which answers when the test wants it to. Nobody's real one is touched.
#pragma once

#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <utility>

#include "core/clipboard.h"

class FakeClipboard : public soundhud::Clipboard {
public:
    std::optional<std::wstring> text;
    bool refuses = false;  // somebody else has it, and keeps it

    void Put(std::wstring words, std::function<void(bool)> done) override {
        waiting_.push_back([this, words = std::move(words), done = std::move(done)] {
            if (!refuses) text = words;
            done(!refuses);
        });
    }
    void Take(size_t most, std::function<void(std::optional<std::wstring>)> done) override {
        waiting_.push_back([this, most, done = std::move(done)] { done(!refuses && text && text->size() <= most ? text : std::nullopt); });
    }
    // Answers everything that it has been asked.
    void Answer() {
        for (; !waiting_.empty(); waiting_.pop_front()) waiting_.front()();
    }
    size_t Waiting() const { return waiting_.size(); }

private:
    std::deque<std::function<void()>> waiting_;
};
