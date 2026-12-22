#include "widgets/cover_tones.h"

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <list>
#include <utility>

#include "core/ui_thread.h"
#include "ui/picture.h"

namespace soundhud::widgets::cover_tones {

namespace {

constexpr size_t kMost = 4;  // covers remembered, for a piece that is gone back to: each is some hundred kilobytes
constexpr int kSize = 40;    // pixels each way: the colours are the same as in a large one, and nothing small counts

struct Known {
    std::shared_ptr<const Cover> cover;
    bool done = false;
    std::optional<Tones> tones;
    std::vector<Ready> waiting;
};

// Touched on the UI thread only, and never destroyed: an answer may still be on its way at exit.
std::list<std::shared_ptr<Known>>& All() {
    static auto* all = new std::list<std::shared_ptr<Known>>;  // the last used first
    return *all;
}

std::optional<Tones> Read(const Cover& cover) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const std::shared_ptr<const ui::Pixels> pixels = ui::Artwork::Decode(cover, kSize);
    if (SUCCEEDED(com)) CoUninitialize();
    return pixels ? TonesOf(*pixels) : std::nullopt;
}

}  // namespace

bool Get(const std::shared_ptr<const Cover>& cover, std::optional<Tones>* now, Ready ready) {
    auto& all = All();
    // A player hands the same picture over once more with every change of anything.
    const auto it = std::ranges::find_if(all, [&](const auto& known) { return known->cover == cover || *known->cover == *cover; });
    if (it != all.end()) {
        all.splice(all.begin(), all, it);
        if (all.front()->done) return *now = all.front()->tones, true;
        all.front()->waiting.push_back(std::move(ready));
        return false;
    }
    all.push_front(std::make_shared<Known>(Known{.cover = cover, .waiting = {std::move(ready)}}));
    if (all.size() > kMost) all.pop_back();
    auto job = std::make_unique<std::shared_ptr<Known>>(all.front());
    const auto work = [](PTP_CALLBACK_INSTANCE, void* context) {
        const std::unique_ptr<std::shared_ptr<Known>> known(static_cast<std::shared_ptr<Known>*>(context));
        ui_thread::Post([known = *known, tones = Read(*(*known)->cover)] {
            known->done = true;
            known->tones = tones;
            for (const Ready& each : std::exchange(known->waiting, {})) each(tones);
        });
    };
    if (TrySubmitThreadpoolCallback(work, job.get(), nullptr)) {
        job.release();
        return false;
    }
    all.pop_front();
    *now = {};
    return true;
}

}  // namespace soundhud::widgets::cover_tones
