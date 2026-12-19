#include "core/clipboard.h"

#include <windows.h>

#include <algorithm>
#include <deque>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>

#include "core/as_user.h"
#include "core/log.h"
#include "core/reach.h"
#include "core/ui_thread.h"
#include "core/utf8.h"

namespace soundhud {

namespace {

// ---------------------------------------------------------------- that of Windows

// Has the clipboard for as long as it lives, if it can be had within 0.3 s. Programs that watch it open it each time
// something is put there.
class Opened {
public:
    explicit Opened(HWND owner) {
        for (int i = 0; i < 30 && !(open_ = OpenClipboard(owner)); ++i) Sleep(10);
        if (!open_) Log(L"the clipboard cannot be opened (%u)", GetLastError());
    }
    ~Opened() {
        if (open_) CloseClipboard();
    }
    Opened(const Opened&) = delete;
    Opened& operator=(const Opened&) = delete;
    explicit operator bool() const { return open_; }

private:
    bool open_ = false;
};

bool PutText(const std::wstring& text) {
    if (!MayUseClipboard()) return false;
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) return false;
    if (void* to = GlobalLock(memory)) {
        memcpy(to, text.c_str(), bytes);
        GlobalUnlock(memory);
    }
    // Whoever empties the clipboard owns it from then on, and that has to be a window.
    const HWND owner = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    bool put = false;
    if (const Opened open{owner}; open && EmptyClipboard()) put = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
    if (!put) GlobalFree(memory);  // otherwise it is the clipboard's
    if (owner) DestroyWindow(owner);
    return put;
}

std::optional<std::wstring> TakeText(size_t most) {
    if (!MayUseClipboard() || !IsClipboardFormatAvailable(CF_UNICODETEXT)) return {};
    const Opened open{nullptr};
    const HGLOBAL memory = open ? GetClipboardData(CF_UNICODETEXT) : nullptr;
    const auto* text = memory ? static_cast<const wchar_t*>(GlobalLock(memory)) : nullptr;
    if (!text) return {};
    // It may be without its end, and it may be very long.
    const size_t there = std::min(GlobalSize(memory) / sizeof(wchar_t), most + 1);
    const size_t length = static_cast<size_t>(std::find(text, text + there, L'\0') - text);
    std::optional<std::wstring> taken;
    if (length <= most) taken.emplace(text, length);
    GlobalUnlock(memory);
    return taken;
}

// One thing after the other on a thread of its own, which is there only while there is something to do. Nobody waits for
// it, not even at the end: the program whose text is asked for may never answer.
class Worker {
public:
    void Do(std::function<void()> work) {
        std::lock_guard hold(state_->lock);
        state_->waiting.push_back(std::move(work));
        if (std::exchange(state_->running, true)) return;
        std::thread([state = state_] {
            for (;;) {
                std::function<void()> next;
                {
                    std::lock_guard hold(state->lock);
                    if (state->waiting.empty()) {
                        state->running = false;
                        return;
                    }
                    next = std::move(state->waiting.front());
                    state->waiting.pop_front();
                }
                next();
            }
        }).detach();
    }

private:
    struct State {
        std::mutex lock;
        std::deque<std::function<void()>> waiting;
        bool running = false;
    };
    const std::shared_ptr<State> state_ = std::make_shared<State>();
};

class OfWindows : public Clipboard {
public:
    void Put(std::wstring text, std::function<void(bool)> done) override {
        worker_.Do([text = std::move(text), done = std::move(done)] { ui_thread::Post([done, put = PutText(text)] { done(put); }); });
    }
    void Take(size_t most, std::function<void(std::optional<std::wstring>)> done) override {
        worker_.Do([most, done = std::move(done)] { ui_thread::Post([done, text = TakeText(most)] { done(text); }); });
    }

private:
    Worker worker_;
};

// ---------------------------------------------------------------- a file in place of it

class InFile : public Clipboard {
public:
    explicit InFile(std::wstring path) : path_(std::move(path)) {}

    void Put(std::wstring text, std::function<void(bool)> done) override {
        const std::string bytes = ToUtf8(text);
        DWORD written = 0;
        const HANDLE file = Open(GENERIC_WRITE, CREATE_ALWAYS);
        const bool put = file != INVALID_HANDLE_VALUE && WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
        ui_thread::Post([done = std::move(done), put] { done(put); });
    }
    void Take(size_t most, std::function<void(std::optional<std::wstring>)> done) override {
        // A character takes three bytes at most, and one more byte tells that there is more.
        std::string bytes(most * 3 + 1, '\0');
        DWORD read = 0;
        const HANDLE file = Open(GENERIC_READ, OPEN_EXISTING);
        const bool ok = file != INVALID_HANDLE_VALUE && ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
        std::optional<std::wstring> text;
        if (ok && read < bytes.size()) text = FromUtf8(std::string_view(bytes).substr(0, read));
        if (text && text->size() > most) text.reset();
        ui_thread::Post([done = std::move(done), text = std::move(text)] { done(text); });
    }

private:
    HANDLE Open(DWORD access, DWORD how) const {
        const as_user::Scope user;
        return user ? CreateFileW(path_.c_str(), access, FILE_SHARE_READ, nullptr, how, FILE_ATTRIBUTE_NORMAL, nullptr) : INVALID_HANDLE_VALUE;
    }

    const std::wstring path_;
};

}  // namespace

std::shared_ptr<Clipboard> SystemClipboard() { return std::make_shared<OfWindows>(); }
std::shared_ptr<Clipboard> FileClipboard(std::wstring path) { return std::make_shared<InFile>(std::move(path)); }

}  // namespace soundhud
