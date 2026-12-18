#pragma once
#include <cstddef>
#include <limits>

namespace xrans {
#if defined(__AVX512F__)
inline constexpr unsigned default_lanes = 8;
#elif defined(__AVX2__)
inline constexpr unsigned default_lanes = 4;
#else
inline constexpr unsigned default_lanes = 2;
#endif
inline constexpr auto unlimited = (std::numeric_limits<std::size_t>::max)();
inline constexpr std::size_t key_bytes = 32, nonce_bytes = 32;

// Experimental throughout. The round-count guard only avoids accidental
// reductions. 4 and 5 rounds have known confidentiality failures.
// No number of rounds is claimed to be secure.
struct parameters final {
    unsigned state_bits = 512;
    unsigned lanes = default_lanes;
    std::size_t max_message_bytes = unlimited;
    unsigned rounds = 12;
    bool allow_reduced_rounds = false;
    unsigned batch = (state_bits == 512 && lanes > 1 ? 2u : 1u);
};

namespace detail {
consteval bool supported(parameters p) {
    return p.state_bits>=512 && p.state_bits<=2048 && p.state_bits%512==0 &&
           (p.lanes==1 || p.lanes==2 || p.lanes==4 || p.lanes==8) &&
           (p.batch==1 || (p.batch==2 && p.lanes>1) || (p.batch==4 && p.state_bits==512 && p.lanes>1)) &&
           p.rounds>=4 && p.rounds<=24 &&
           (p.rounds>=12 || p.allow_reduced_rounds);
}
} // namespace detail
} // namespace xrans
