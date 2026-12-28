#pragma once
// Paths as UTF-8 text and back. path::string() uses the Windows code page and throws on a name that does not fit it.

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>

namespace RuffLootFilter {

// Empty when memory runs out. A name that is not valid UTF-16 gets U+FFFD in place of the bad part.
[[nodiscard]] inline std::string Utf8(const std::filesystem::path& path) noexcept {
    try {
        const std::wstring& wide = path.native();
        const int from = static_cast<int>(wide.size());
        std::string out(static_cast<std::size_t>(WideCharToMultiByte(CP_UTF8, 0, wide.data(), from, nullptr, 0, nullptr, nullptr)), '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide.data(), from, out.data(), static_cast<int>(out.size()), nullptr, nullptr);
        return out;
    } catch (...) {
        return {};
    }
}

// The same with `/` between the folders, as selected_filter holds it.
[[nodiscard]] inline std::string GenericUtf8(const std::filesystem::path& path) noexcept {
    auto out = Utf8(path);
    std::replace(out.begin(), out.end(), '\\', '/');
    return out;
}

[[nodiscard]] inline std::filesystem::path PathOf(std::string_view utf8) noexcept {
    try {
        const int from = static_cast<int>(utf8.size());
        std::wstring wide(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, utf8.data(), from, nullptr, 0)), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), from, wide.data(), static_cast<int>(wide.size()));
        return std::filesystem::path(std::move(wide));
    } catch (...) {
        return {};
    }
}

} // namespace RuffLootFilter
