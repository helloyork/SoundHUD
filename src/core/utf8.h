// From the text of files to that of Windows, and back.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace soundhud {

// Nothing where it is not valid UTF-8.
std::optional<std::wstring> FromUtf8(std::string_view utf8);
// Half of a surrogate pair becomes U+FFFD.
std::string ToUtf8(std::wstring_view text);

}  // namespace soundhud
