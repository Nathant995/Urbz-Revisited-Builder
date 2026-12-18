#pragma once
#include <atomic>
#include <cstdint>
#if defined(_MSC_VER) && defined(_M_X64)
#include <intrin.h>
#endif
namespace portable {
inline uint64_t high64(uint64_t a, uint64_t b) noexcept {
#if defined(_MSC_VER) && defined(_M_X64)
    uint64_t hi;
    _umul128(a,b,&hi);
    return hi;
#else
    const uint64_t al=uint32_t(a), ah=a>>32, bl=uint32_t(b), bh=b>>32;
    const uint64_t x=ah*bl+((al*bl)>>32);
    const uint64_t y=al*bh+uint32_t(x);
    return ah*bh+(x>>32)+(y>>32);
#endif
}
constexpr uint16_t swap16(uint16_t a) { return uint16_t((a>>8)|(a<<8)); }
constexpr uint32_t swap32(uint32_t a) { return (uint32_t(swap16(uint16_t(a)))<<16) | swap16(uint16_t(a>>16)); }
#if defined(__cpp_lib_atomic_ref)
// Default std::atomic_ref operations are sequentially consistent.
inline int32_t increment(int32_t* p) { return ++std::atomic_ref<int32_t>(*p); }
inline int32_t decrement(int32_t* p) { return --std::atomic_ref<int32_t>(*p); }
template<class T> inline T exchange(T* p,T n) { return std::atomic_ref<T>(*p).exchange(n); }
inline uint32_t addPrevious(uint32_t* p,uint32_t n) { return std::atomic_ref<uint32_t>(*p).fetch_add(n); }
template<class T> bool compare(T* p,T* expected,T desired) {
    return std::atomic_ref<T>(*p).compare_exchange_strong(*expected,desired);
}
#elif defined(__clang__) || defined(__GNUC__)
inline int32_t increment(int32_t* p) {return __atomic_add_fetch(p,1,__ATOMIC_SEQ_CST);}
inline int32_t decrement(int32_t* p) {return __atomic_sub_fetch(p,1,__ATOMIC_SEQ_CST);}
template<class T> inline T exchange(T* p,T n) {return __atomic_exchange_n(p,n,__ATOMIC_SEQ_CST);}
inline uint32_t addPrevious(uint32_t* p,uint32_t n) {return __atomic_fetch_add(p,n,__ATOMIC_SEQ_CST);}
template<class T> bool compare(T* p,T* expected,T desired) {
    return __atomic_compare_exchange_n(p,expected,desired,false,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST);
}
#else
#error C++20 atomic_ref required
#endif
}
