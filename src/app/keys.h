// The keys that features listen to (Keys in features/feature.h), on top of the keyboard hook: who wants which key, and who
// is told when the hook reports one. The hook knows keys and not who asked for them, so that it has one thing to look up
// for each keystroke, however many features listen.
//
// UI thread only.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "features/feature.h"
#include "wheel/hook.h"

namespace soundhud {

class HookKeys : public Keys {
public:
    // The hook must live longer than this; what is given back need not.
    explicit HookKeys(wheel::KeyRequests& hook);

    Listening Hold(uint32_t key, std::function<void(bool down)> handler) override;
    Listening Take(std::vector<uint32_t> keys, std::function<void(uint32_t key, bool repeat)> handler) override;
    Listening Pick(std::function<void(uint32_t key)> handler) override;

    // What the hook has posted: Down, Up, Taken or Picked. Other events have nothing to do with this.
    void OnEvent(wheel::Event event, const wheel::KeyNews& news);

private:
    struct Holding;
    struct Taking;
    struct Picking;
    struct Book;
    std::shared_ptr<Book> book_;
};

}  // namespace soundhud
