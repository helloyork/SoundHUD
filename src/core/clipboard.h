// The clipboard, as far as SoundHUD needs it: a piece of text goes there, or comes from there.
//
// It belongs to the user, like what they listen to: whatever is put there takes the place of what they had copied, and
// Windows can keep all of it in a history. So a SoundHUD that runs for a check never touches it (MayUseClipboard in
// core/reach.h) and has a file in place of it, which the check can write and read as well.
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace soundhud {

// UI thread only. Both answer there, later: another program may have the clipboard at the moment, or takes its time to
// hand out what it has copied. In the order they were asked for.
class Clipboard {
public:
    virtual ~Clipboard() = default;
    // Puts the text there. `done` is told whether it is there.
    virtual void Put(std::wstring text, std::function<void(bool put)> done) = 0;
    // The text that is there. Nothing where there is none, or more than `most` characters, or no way to get at it.
    virtual void Take(size_t most, std::function<void(std::optional<std::wstring> text)> done) = 0;
};

// That of Windows.
std::shared_ptr<Clipboard> SystemClipboard();
// A file with the text in UTF-8.
std::shared_ptr<Clipboard> FileClipboard(std::wstring path);

}  // namespace soundhud
