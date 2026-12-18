#pragma once
// XRANS permutation. Research only. No production security claim.
#include "../config.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
namespace xrans::detail {
using u64=std::uint64_t;
using byte=std::byte;
using input=std::array<byte,32>;
using view=std::span<const byte>;
using writable=std::span<byte>;
static_assert(CHAR_BIT==8 && sizeof(std::size_t)<=8);
static_assert(std::endian::native==std::endian::big || std::endian::native==std::endian::little);
template<unsigned B> using state=std::array<u64,B/64>;

inline constexpr u64 le(u64 v) noexcept {
    if constexpr(std::endian::native==std::endian::big) return std::byteswap(v);
    return v;
}
inline u64 read(const byte* p) noexcept {
    u64 v;
    std::memcpy(&v,p,8);
    return le(v);
}
inline void store(byte* p,u64 v) noexcept {
    v=le(v);
    std::memcpy(p,&v,8);
}
template<std::size_t N> inline void erase(std::array<u64,N>& a) noexcept {
    volatile u64* p=a.data();
    for(std::size_t i=0;i<N;++i) p[i]=0;
}
inline void wipe(writable a) noexcept {
    volatile byte* p=a.data();
    for(std::size_t i=0;i<a.size();++i) p[i]=byte{};
}
template<unsigned N,class F>
inline void repeat(F&& f) noexcept {
    [&]<unsigned... I>(std::integer_sequence<unsigned,I...>){
        (f(std::integral_constant<unsigned,I>{}), ...);
    }(std::make_integer_sequence<unsigned,N>{});
}

// SplitMix64 finalizer generates public constants at compile time only.
// Round r uses consecutive constants 4r ... 4r+C-1 for C cells.
inline constexpr auto constants=[]() consteval {
    std::array<std::array<u64,4>,24> table{};
    u64 seed=0;
    for(auto& row:table) for(auto& v:row) {
        seed+=0x9e3779b97f4a7c15ULL;
        v=seed;
        v=(v^(v>>30))*0xbf58476d1ce4e5b9ULL;
        v=(v^(v>>27))*0x94d049bb133111ebULL;
        v^=v>>31;
    }
    return table;
}();

// Word-major storage. One row contains L independent 64-bit words.
// No machine vector types. Routing is a fixed rename in the C++ expression.
template<unsigned B,unsigned L> struct alignas(L*8) planes {
    u64 v[B/64][L];
};

template<unsigned N, std::size_t W, std::size_t... I>
inline void bytes_rotate(u64 (&a)[W],std::index_sequence<I...>) noexcept {
    using bytes=std::array<unsigned char,8*W>;
    const auto src=std::bit_cast<bytes>(a);
    const bytes dst{src[(I&~std::size_t{7})+((I+8-N)%8)]...};
    std::memcpy(a,dst.data(),sizeof(a));
}

template<unsigned B,unsigned L>
inline void round(const planes<B,L>& in,planes<B,L>& out,
                  const std::array<u64,4>& rc) noexcept {
    constexpr unsigned cells=B/512;
    repeat<cells>([&](auto c){
        constexpr unsigned k=8*c;
        // A byte permutation expresses the same rotation on little-endian
        // SSSE3/AVX2. AVX-512 can directly rotate each 64-bit element.
#if defined(__SSSE3__) && !defined(__AVX512F__)
        constexpr bool shuffle=L>1 && std::endian::native==std::endian::little;
#else
        constexpr bool shuffle=false;
#endif
        const auto finish=[&](unsigned j,u64 y0,u64 y1,u64 y2,u64 y3,
                             u64 y4,u64 y5,u64 y6,u64 y7) {
            // Chi on disjoint cycles (0,5,2,7,3) and (4,1,6). Each
            // output goes to a different word position in its target cell.
            out.v[8*((c+0)%cells)+2][j]=y0^(~y5&y2)^rc[c];
            out.v[8*((c+5)%cells)+7][j]=y5^(~y2&y7);
            out.v[8*((c+2)%cells)+0][j]=y2^(~y7&y3);
            out.v[8*((c+7)%cells)+4][j]=y7^(~y3&y0);
            out.v[8*((c+3)%cells)+6][j]=y3^(~y0&y5);
            out.v[8*((c+4)%cells)+3][j]=y4^(~y1&y6);
            out.v[8*((c+1)%cells)+5][j]=y1^(~y6&y4);
            out.v[8*((c+6)%cells)+1][j]=y6^(~y4&y1);
        };
        planes<512,L> t;
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC unroll 1
#endif
        for(unsigned j=0;j<L;++j){
            const auto x0=in.v[k][j], x1=in.v[k+1][j], x2=in.v[k+2][j], x3=in.v[k+3][j];
            const auto x4=in.v[k+4][j], x5=in.v[k+5][j], x6=in.v[k+6][j], x7=in.v[k+7][j];
            const auto a=(x0^x1)^(x2^x3), b=(x4^x5)^(x6^x7);
            const auto lo=a^std::rotl(b,17), hi=b^std::rotl(a,41);
            const auto y0=std::rotl(x0^lo, 1), y4=std::rotl(x4^hi,47);
            const auto y2=std::rotl(x2^lo,19), y6=std::rotl(x6^hi,55);
            if constexpr(shuffle) {
                t.v[0][j]=y0; t.v[1][j]=x1^lo;
                t.v[2][j]=y2; t.v[3][j]=x3^lo;
                t.v[4][j]=y4; t.v[5][j]=x5^hi;
                t.v[6][j]=y6; t.v[7][j]=x7^hi;
            } else {
                const auto y1=std::rotl(x1^lo, 8), y5=std::rotl(x5^hi,24);
                const auto y3=std::rotl(x3^lo,32), y7=std::rotl(x7^hi,16);
                finish(j,y0,y1,y2,y3,y4,y5,y6,y7);
            }
        }
        if constexpr(shuffle) {
            bytes_rotate<1>(t.v[1],std::make_index_sequence<8*L>{});
            bytes_rotate<4>(t.v[3],std::make_index_sequence<8*L>{});
            bytes_rotate<3>(t.v[5],std::make_index_sequence<8*L>{});
            bytes_rotate<2>(t.v[7],std::make_index_sequence<8*L>{});
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC unroll 1
#endif
            for(unsigned j=0;j<L;++j){
                finish(j,t.v[0][j],t.v[1][j],t.v[2][j],t.v[3][j],
                         t.v[4][j],t.v[5][j],t.v[6][j],t.v[7][j]);
            }
        }
    });
}

template<unsigned R,unsigned B,unsigned L>
inline void permute(planes<B,L>& x) noexcept {
    planes<B,L> y;
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC unroll 1
#endif
    for(unsigned r=0;r+1<R;r+=2) {
        round(x,y,constants[r]);
        round(y,x,constants[r+1]);
    }
    if constexpr(R%2) {
        round(x,y,constants[R-1]);
        x=y;
    }
}

template<unsigned B,unsigned R>
#if defined(__GNUC__) || defined(__clang__)
[[gnu::noinline,gnu::flatten]]
#endif
inline void permute_one(state<B>& s) noexcept {
    planes<B,1> x;
    for(unsigned i=0;i<B/64;++i) x.v[i][0]=s[i];
    permute<R>(x);
    for(unsigned i=0;i<B/64;++i) s[i]=x.v[i][0];
}

template<unsigned B,unsigned R>
inline state<B> derive(const input& k) noexcept {
    state<B> seed{};
    for(unsigned i=0;i<4;++i) seed[i]=read(k.data()+8*i);
    seed[4]=0x31534e415258ULL; // XRANS1 in little-endian bytes
    seed[5]=B;
    seed[6]=R;
    seed[7]=1;
    permute_one<B,R>(seed);
    return seed;
}
} // namespace xrans::detail
