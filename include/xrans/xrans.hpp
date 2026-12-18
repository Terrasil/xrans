#pragma once
// XRANS research prototype, for synthetic inputs only. Never reuse a
// (key, nonce) pair. Unauthenticated. A wrong key or tampering is not detected.
#include "detail/stream.hpp"

namespace xrans {
struct key final {
    detail::input bytes;
    explicit constexpr key(const detail::input& value) noexcept : bytes(value) {}
    key(const key&) = delete;
    key& operator=(const key&) = delete;
    ~key() noexcept { detail::wipe(bytes); }
};
struct nonce final {
    detail::input bytes;
    explicit constexpr nonce(const detail::input& value) noexcept : bytes(value) {}
};

template<parameters P = parameters{}>
    requires (detail::supported(P))
struct config final {
    using key = xrans::key;
    using nonce = xrans::nonce;
    static constexpr parameters settings = P;
    static constexpr unsigned state_bits = P.state_bits, rounds = P.rounds, lanes = P.lanes;
    static constexpr unsigned batch = P.batch, parallel_states = lanes*batch;
    static constexpr unsigned word_bits = 64;
    static constexpr std::size_t state_bytes = state_bits / 8;
    static constexpr unsigned max_rounds = 24;
    using word_type = detail::u64;
    static_assert(sizeof(detail::state<state_bits>) == state_bytes);
    static constexpr std::size_t group_bytes = state_bytes*lanes;
    static constexpr std::size_t batch_bytes = group_bytes*batch;
    static constexpr std::size_t max_message_bytes = P.max_message_bytes;
    static constexpr bool experimental = true;

    class prepared_key final {
        detail::state<state_bits> seed_;
    public:
        explicit prepared_key(const key& k) noexcept
            : seed_(detail::derive<state_bits, rounds>(k.bytes)) {}
        prepared_key(const prepared_key&) = delete;
        prepared_key& operator=(const prepared_key&) = delete;
        ~prepared_key() noexcept { detail::erase(seed_); }

        // Every call starts at block zero. Do not split a message across
        // repeated calls with the same nonce. Success only checks the buffers.
        [[nodiscard]] bool encrypt(detail::writable data, const nonce& n) const noexcept {
            if (data.size() > max_message_bytes || detail::overlap(data, n.bytes) ||
                detail::overlap(data, detail::object_bytes(*this))) return false;
            if (data.empty()) return true;
            detail::stream<state_bits,rounds> message{seed_,n.bytes};
            message.template apply<parallel_states,false>(data,data);
            return true;
        }

        [[nodiscard]] bool decrypt(detail::writable data, const nonce& n) const noexcept {
            return encrypt(data,n);
        }
        [[nodiscard]] bool encrypt(detail::view src, detail::writable dst, const nonce& n) const noexcept {
            if (dst.size()<src.size() || src.size()>max_message_bytes) return false;
            dst=dst.first(src.size());
            if (src.data()==dst.data()) return encrypt(dst,n);
            if (detail::overlap(src,dst) || detail::overlap(dst,n.bytes) ||
                detail::overlap(dst,detail::object_bytes(*this))) return false;
            if (src.empty()) return true;
            detail::stream<state_bits,rounds> message{seed_,n.bytes};
            message.template apply<parallel_states,true>(src,dst);
            return true;
        }

        [[nodiscard]] bool decrypt(detail::view src, detail::writable dst, const nonce& n) const noexcept {
            return encrypt(src,dst,n);
        }
    };

    [[nodiscard]] static bool encrypt(detail::writable data, const key& k, const nonce& n) noexcept {
        if (detail::overlap(data, k.bytes)) return false;
        return prepared_key{k}.encrypt(data,n);
    }
    [[nodiscard]] static bool decrypt(detail::writable data, const key& k, const nonce& n) noexcept {
        return encrypt(data,k,n);
    }
    [[nodiscard]] static bool encrypt(detail::view src, detail::writable dst,
                                      const key& k, const nonce& n) noexcept {
        if (dst.size()<src.size() || detail::overlap(dst.first(src.size()), k.bytes)) return false;
        return prepared_key{k}.encrypt(src,dst,n);
    }
    [[nodiscard]] static bool decrypt(detail::view src, detail::writable dst,
                                      const key& k, const nonce& n) noexcept {
        return encrypt(src,dst,k,n);
    }
};

using defaults = config<>;
using prepared_key = defaults::prepared_key;

[[nodiscard]] inline bool encrypt(detail::writable data, const key& k, const nonce& n) noexcept {
    return defaults::encrypt(data,k,n);
}
[[nodiscard]] inline bool decrypt(detail::writable data, const key& k, const nonce& n) noexcept {
    return defaults::decrypt(data,k,n);
}
[[nodiscard]] inline bool encrypt(detail::view src, detail::writable dst,
                                  const key& k, const nonce& n) noexcept {
    return defaults::encrypt(src,dst,k,n);
}
[[nodiscard]] inline bool decrypt(detail::view src, detail::writable dst,
                                  const key& k, const nonce& n) noexcept {
    return defaults::decrypt(src,dst,k,n);
}
} // namespace xrans
