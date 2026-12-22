// A piece of music that is made up, with a cover, and a player that plays it.
#pragma once

#include <windows.h>

#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/language.h"
#include "core/store.h"
#include "fake_players.h"
#include "fake_sessions.h"

namespace soundhud {

using namespace std::chrono_literals;

inline constexpr wchar_t kPlayer[] = L"Player.exe";

inline media::Clock::time_point Noon() { return media::Clock::time_point(std::chrono::hours(500000)); }

// A picture as a bitmap file. `at` says what is where, from 0 to 1 from the left and from the bottom.
inline std::shared_ptr<const media::Cover> CoverOf(const std::function<uint32_t(float u, float v)>& at) {
    constexpr int kSide = 300;
    auto f = std::make_shared<media::Cover>(54 + kSide * kSide * 4);
    const auto put = [&](size_t at, uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) (*f)[at + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    (*f)[0] = 'B', (*f)[1] = 'M';
    put(2, static_cast<uint32_t>(f->size()), 4), put(10, 54, 4), put(14, 40, 4);
    put(18, kSide, 4), put(22, kSide, 4), put(26, 1, 2), put(28, 32, 2), put(34, kSide * kSide * 4, 4);
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x) put(54 + (static_cast<size_t>(y) * kSide + x) * 4, at(static_cast<float>(x) / kSide, static_cast<float>(y) / kSide), 4);
    return f;
}

// One that could be a cover: hills under a low sun.
inline std::shared_ptr<const media::Cover> MakeCover() {
    return CoverOf([](float u, float v) -> uint32_t {
        const float hill = 0.28f + 0.07f * std::sin(u * 7), slope = 0.16f + 0.05f * std::sin(u * 11 + 1);
        if (v < slope) return 0x2A2340;
        if (v < hill) return 0x4A3B62;
        if (std::hypot(u - 0.66f, v - 0.5f) < 0.13f) return 0xFFE9B0;
        return (static_cast<uint32_t>(250 - 110 * v) << 16) | (static_cast<uint32_t>(150 - 70 * v) << 8) | static_cast<uint32_t>(90 + 80 * v);
    });
}

inline media::Player Piece() {
    media::Player p;
    p.ref = {kPlayer, 0};
    p.name = L"Player";
    p.title = Sample(L"Sunset by the Sea", L"海边的日落");
    p.artist = Sample(L"Morning Radio", L"晨间电台");
    p.cover = MakeCover();
    p.playback = media::Playback::Playing;
    p.duration = 247s;
    p.position = 103s;
    p.asOf = Noon();
    return p;
}

struct Surrounding {
    Store settings, state;
    FakeNotices notices;
    FakeShell shell;
    Services services{settings, state, notices, shell};
};

inline std::shared_ptr<FakePlayers> PlayersWith(const std::optional<media::Player>& piece) {
    auto players = std::make_shared<FakePlayers>();
    wchar_t windows[MAX_PATH] = L"";
    GetWindowsDirectoryW(windows, MAX_PATH);
    players->programs[kPlayer] = std::wstring(windows) + L"\\explorer.exe";
    players->Set({.players = piece ? std::vector{*piece} : std::vector<media::Player>{}, .system = piece ? 0 : -1});
    return players;
}

}  // namespace soundhud
