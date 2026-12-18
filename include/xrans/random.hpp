#pragma once
// Optional OS-backed random keys and nonces. Link bcrypt on Windows.
#include <xrans/xrans.hpp>
#include <array>
#include <cstddef>
#include <optional>
#include <span>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#    define XRANS_RANDOM_DEFINED_NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#    define XRANS_RANDOM_DEFINED_LEAN
#  endif
#  include <windows.h>
#  include <bcrypt.h>
#  ifdef XRANS_RANDOM_DEFINED_LEAN
#    undef WIN32_LEAN_AND_MEAN
#    undef XRANS_RANDOM_DEFINED_LEAN
#  endif
#  ifdef XRANS_RANDOM_DEFINED_NOMINMAX
#    undef NOMINMAX
#    undef XRANS_RANDOM_DEFINED_NOMINMAX
#  endif
#  if defined(_MSC_VER)
#    pragma comment(lib, "bcrypt.lib")
#  endif
#elif defined(__linux__) && __has_include(<sys/random.h>) && \
      (!defined(__ANDROID__) || (defined(__ANDROID_API__) && __ANDROID_API__ >= 28))
#  include <cerrno>
#  include <sys/random.h>
#  define XRANS_RANDOM_HAS_GETRANDOM
#elif defined(__APPLE__) || defined(__FreeBSD__)
#  include <stdlib.h>
#endif

namespace xrans {
namespace detail::system_random {
using material = std::array<std::byte, 32>;

[[nodiscard]] inline bool fill(material& out) noexcept {
#if defined(_WIN32)
    return ::BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(out.data()),
                             static_cast<ULONG>(out.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#elif defined(XRANS_RANDOM_HAS_GETRANDOM)
    std::size_t done = 0;
    while (done < out.size()) {
        const auto n = ::getrandom(out.data() + done, out.size() - done, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        done += static_cast<std::size_t>(n);
    }
    return true;
#elif defined(__APPLE__) || defined(__FreeBSD__)
    ::arc4random_buf(out.data(), out.size());
    return true;
#else
    (void)out;
    return false;
#endif
}

// Clear the temporary on every return path, including partial reads.
struct scratch {
    material bytes{};
    scratch() = default;
    scratch(const scratch&) = delete;
    scratch& operator=(const scratch&) = delete;
    ~scratch() noexcept { xrans::detail::wipe(std::span<std::byte>{bytes}); }
};

template<class T>
[[nodiscard]] inline std::optional<T> generate() noexcept {
    scratch tmp;
    if (!fill(tmp.bytes)) return std::nullopt;
    // Construct the result in place, even when T cannot be copied or moved.
    return std::optional<T>{std::in_place, tmp.bytes};
}
} // namespace detail::system_random

// An empty result means the OS generator failed or is unavailable.
[[nodiscard]] inline std::optional<key> generate_key() noexcept {
    return detail::system_random::generate<key>();
}

// Generate a fresh nonce for every seal operation under the same key.
[[nodiscard]] inline std::optional<nonce> generate_nonce() noexcept {
    return detail::system_random::generate<nonce>();
}
} // namespace xrans

#ifdef XRANS_RANDOM_HAS_GETRANDOM
#  undef XRANS_RANDOM_HAS_GETRANDOM
#endif
