#include "app/keys.h"

#include <algorithm>
#include <utility>

namespace soundhud {

// `since` is how many requests there had been when each of them began (wheel::KeyRequests): what the hook reports from
// before that is not for them. Without it, a key that is let go of by one feature and held by the next in the middle of a
// press could go down for the second and never come up.
struct HookKeys::Holding {
    uint32_t key = 0, since = 0;
    std::function<void(bool)> handler;
    bool down = false, over = false;
};

struct HookKeys::Taking {
    std::vector<uint32_t> keys;
    uint32_t since = 0;
    std::function<void(uint32_t, bool)> handler;
    uint32_t pressed = 0;  // the last one, which is the one that repeats
    bool Has(uint32_t key) const { return std::ranges::find(keys, key) != keys.end(); }
};

struct HookKeys::Picking {
    uint32_t since = 0;
    std::function<void(uint32_t)> handler;
};

struct HookKeys::Book {
    wheel::KeyRequests& hook;
    std::vector<std::shared_ptr<Holding>> holding;
    std::vector<std::shared_ptr<Taking>> taking;  // the last one asked for at the end
    std::shared_ptr<Picking> picking;

    bool Held(uint32_t key) const {
        return std::ranges::any_of(holding, [key](const auto& h) { return h->key == key; });
    }
    bool Taken(uint32_t key) const {
        return std::ranges::any_of(taking, [key](const auto& t) { return t->Has(key); });
    }

    void End(const std::shared_ptr<Holding>& h) {
        h->over = true;
        std::erase(holding, h);
        if (!Held(h->key)) hook.Watch(h->key, false);
    }
    void End(const std::shared_ptr<Taking>& t) {
        std::erase(taking, t);
        for (const uint32_t key : t->keys)
            if (!Taken(key)) hook.Take(key, false);
    }
    void End(const std::shared_ptr<Picking>& p) {
        if (picking != p) return;  // answered, or another came after it
        picking = nullptr;
        hook.Pick(false);
    }
};

namespace {

// What the feature keeps: when the last copy of it goes, `entry` ends, if the book is still there.
template <class Book, class Entry>
Keys::Listening Until(const std::shared_ptr<Book>& book, const std::shared_ptr<Entry>& entry) {
    return Keys::Listening(entry.get(), [book = std::weak_ptr<Book>(book), entry](void*) {
        if (const std::shared_ptr<Book> still = book.lock()) still->End(entry);
    });
}

}  // namespace

HookKeys::HookKeys(wheel::KeyRequests& hook) : book_(std::make_shared<Book>(Book{hook})) {}

Keys::Listening HookKeys::Hold(uint32_t key, std::function<void(bool)> handler) {
    if (!key || key >= 256) return nullptr;
    const auto h = std::make_shared<Holding>(Holding{.key = key, .handler = std::move(handler)});
    if (!book_->Held(key)) book_->hook.Watch(key, true);
    h->since = book_->hook.Asked();
    book_->holding.push_back(h);
    return Until(book_, h);
}

Keys::Listening HookKeys::Take(std::vector<uint32_t> keys, std::function<void(uint32_t, bool)> handler) {
    const auto t = std::make_shared<Taking>(Taking{.keys = std::move(keys), .handler = std::move(handler)});
    for (const uint32_t key : t->keys)
        if (!book_->Taken(key)) book_->hook.Take(key, true);
    t->since = book_->hook.Asked();
    book_->taking.push_back(t);
    return Until(book_, t);
}

Keys::Listening HookKeys::Pick(std::function<void(uint32_t)> handler) {
    const auto p = std::make_shared<Picking>(Picking{.handler = std::move(handler)});
    book_->hook.Pick(true);
    p->since = book_->hook.Asked();
    const std::shared_ptr<Picking> before = std::exchange(book_->picking, p);
    Listening listening = Until(book_, p);
    if (before && before->handler) before->handler(0);
    return listening;
}

void HookKeys::OnEvent(wheel::Event event, const wheel::KeyNews& news) {
    // A handler may end anything and ask for anything, also destroy this object, so from here on it is about copies.
    const std::shared_ptr<Book> book = book_;
    const auto concerns = [&news](const auto& entry) { return news.asked >= entry.since; };
    switch (event) {
    case wheel::Event::Down:
    case wheel::Event::Up: {
        const bool down = event == wheel::Event::Down;
        const std::vector<std::shared_ptr<Holding>> all = book->holding;
        for (const std::shared_ptr<Holding>& h : all) {
            if (h->over || h->key != news.key || h->down == down || !concerns(*h)) continue;
            h->down = down;
            if (h->handler) h->handler(down);
        }
        break;
    }
    case wheel::Event::Taken: {
        book->hook.TakenWasHeard();
        const auto last = std::find_if(book->taking.rbegin(), book->taking.rend(), [&](const auto& t) { return t->Has(news.key); });
        if (last == book->taking.rend()) break;
        const std::shared_ptr<Taking> t = *last;
        // The repeats of a press that was somebody else's are nobody's.
        if (!concerns(*t) || (news.repeat && t->pressed != news.key)) break;
        t->pressed = news.key;
        if (t->handler) t->handler(news.key, news.repeat);
        break;
    }
    case wheel::Event::Picked:
        if (book->picking && concerns(*book->picking)) {
            const std::shared_ptr<Picking> p = std::exchange(book->picking, nullptr);
            if (p->handler) p->handler(news.key);
        }
        break;
    default:
        break;
    }
}

}  // namespace soundhud
