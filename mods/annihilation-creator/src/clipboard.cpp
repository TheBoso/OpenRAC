#include "clipboard.hpp"

#include <cstddef>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <cstdio>
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#include <cstdio>
#endif

namespace annihilation {
namespace {

// More than the longest challenge file: the rest is not read.
[[maybe_unused]] constexpr std::size_t kMost = 4u << 20;

}  // namespace

#if defined(_WIN32)

std::string clipboard_text() {
    std::string text;
    if (!OpenClipboard(nullptr)) return text;
    if (const HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* wide = static_cast<const wchar_t*>(GlobalLock(data))) {
            const std::size_t most = GlobalSize(data) / sizeof(wchar_t);
            std::size_t length = 0;
            while (length < most && length < kMost && wide[length]) ++length;
            const int size = WideCharToMultiByte(CP_UTF8, 0, wide, static_cast<int>(length), nullptr, 0, nullptr, nullptr);
            text.resize(static_cast<std::size_t>(size));
            WideCharToMultiByte(CP_UTF8, 0, wide, static_cast<int>(length), text.data(), size, nullptr, nullptr);
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return text;
}

#elif (defined(__linux__) && !defined(__ANDROID__)) || (defined(__APPLE__) && TARGET_OS_OSX)

std::string clipboard_text() {
    std::string text;
#if defined(__APPLE__)
    FILE* pipe = popen("pbpaste", "r");
#else
    // Wayland's tool, else either of X11's.
    FILE* pipe = popen("wl-paste -n 2>/dev/null || xclip -o -selection clipboard 2>/dev/null || "
                       "xsel -bo 2>/dev/null", "r");
#endif
    if (!pipe) return text;
    char buffer[4096];
    std::size_t got;
    while (text.size() < kMost && (got = fread(buffer, 1, sizeof buffer, pipe)) > 0) text.append(buffer, got);
    pclose(pipe);
    return text;
}

#else

std::string clipboard_text() { return {}; }

#endif

}  // namespace annihilation
