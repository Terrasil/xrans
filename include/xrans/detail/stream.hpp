#pragma once
// Experimental stream cipher without authentication. Synthetic workloads only.
#include "permutation.hpp"

namespace xrans::detail {
inline bool overlap(view a,view b) noexcept {
    if(a.empty() || b.empty()) return false;
    const auto less=std::less<const byte*>{};
    return less(a.data(),b.data()+b.size()) && less(b.data(),a.data()+a.size());
}
template<class T> inline view object_bytes(const T& v) noexcept {
    return std::as_bytes(std::span<const T,1>{&v,1});
}

#if defined(__GNUC__) || defined(__clang__)
#define XRANS_RESTRICT __restrict
#else
#define XRANS_RESTRICT
#endif

template<unsigned B,unsigned R,unsigned L,bool Separate=false>
#if defined(__GNUC__) || defined(__clang__)
[[gnu::noinline,gnu::flatten]]
#endif
#if defined(__GNUC__) && !defined(__clang__) && defined(__x86_64__)
[[gnu::optimize("no-tree-loop-im,no-forward-propagate,no-tree-pre")]]
#endif
inline void expand_full(byte* XRANS_RESTRICT p,std::size_t groups,u64 ctr,
                        const state<B>& XRANS_RESTRICT base,
                        const state<B>& XRANS_RESTRICT mask,
                        const byte* XRANS_RESTRICT src=nullptr) noexcept {
    constexpr unsigned words=B/64, block=B/8;
    for(;groups;--groups,p+=block*L,ctr+=L) {
        planes<B,L> x;
        repeat<words>([&](auto i) {
            for(unsigned j=0;j<L;++j) {
                if constexpr(i==0) x.v[i][j]=base[i]^(ctr+j);
                else if constexpr(i==words-1) x.v[i][j]=base[i]^3;
                else x.v[i][j]=base[i];
            }
        });
        permute<R>(x);
        repeat<words>([&](auto i){
            for(unsigned j=0;j<L;++j) x.v[i][j]^=mask[i];
        });
        for(unsigned j=0;j<L;++j) {
            repeat<words>([&](auto i){
                const unsigned offset=block*j+8*i;
                const auto* from=Separate ? src+offset : p+offset;
                store(p+offset,read(from)^x.v[i][j]);
            });
        }
        if constexpr(Separate) src+=block*L;
    }
}

#undef XRANS_RESTRICT

// Bytes at the end of a stream never change the block numbering or order.
template<unsigned L,unsigned Block,class F>
inline void smaller(std::size_t bytes,const F& f) noexcept {
    if constexpr(L>2) {
        constexpr unsigned size=(L/2)*Block;
        if(bytes>=size) {
            f(std::integral_constant<unsigned,L/2>{});
            bytes-=size;
        }
        smaller<L/2,Block>(bytes,f);
    }
}

template<unsigned B,unsigned R>
struct stream final {
    static constexpr unsigned block=B/8,words=B/64;
    state<B> base,mask;
    stream(const state<B>& seed,const input& n) noexcept:base(seed) {
        for(unsigned i=0;i<4;++i) base[i]^=read(n.data()+8*i);
        permute_one<B,R>(base);
        mask=base;
        mask.back()^=1;
        permute_one<B,R>(mask);
    }
    stream(const stream&)=delete;
    stream& operator=(const stream&)=delete;
    ~stream() noexcept {erase(base); erase(mask);}

    template<unsigned L,bool Separate>
    void apply(view source,writable data) const noexcept {
        u64 counter=0;
        if(const auto groups=data.size()/(block*L)) {
            expand_full<B,R,L,Separate>(data.data(),groups,0,base,mask,Separate?source.data():nullptr);
            source=source.subspan(groups*(block*L));
            counter=groups*L;
            data=data.subspan(groups*(block*L));
        }
        smaller<L,block>(data.size(),[&](auto w) {
            expand_full<B,R,w,Separate>(data.data(),1,counter,base,mask,Separate?source.data():nullptr);
            source=source.subspan(w*block);
            data=data.subspan(w*block);
            counter+=w;
        });
        if constexpr(L>1) {
            if(data.size()>block) {
                alignas(64) std::array<u64,2*words> tmp{};
                auto pair=std::as_writable_bytes(std::span{tmp});
                expand_full<B,R,2>(pair.data(),1,counter,base,mask);
                for(std::size_t i=0;i<data.size();++i) data[i]=source[i]^pair[i];
                erase(tmp);
                return;
            }
        }
        if(!data.empty()) {
            auto x=base;
            x[0]^=counter;
            x.back()^=3;
            permute_one<B,R>(x);
            for(unsigned i=0;i<words;++i) x[i]=le(x[i]^mask[i]);
            const auto stream=std::as_bytes(std::span{x});
            for(std::size_t i=0;i<data.size();++i) data[i]=source[i]^stream[i];
            erase(x);
        }
    }
};
} // namespace xrans::detail
