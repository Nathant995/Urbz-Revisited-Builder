#pragma once
#include <cstdint>
namespace mem {
constexpr uint32_t Offset(uint32_t a) noexcept {
#ifdef XBE_UWP
    // Both views of 64 MiB must share storage. Only the canonical view is committed.
    if (a >= 0xf0000000u && a < 0xf4000000u) return a - 0x70000000u;
#endif
    return a;
}
constexpr bool OrdinarySpan(uint32_t a, uint32_t count) noexcept {
    const uint64_t end = uint64_t(a) + count;
    return count && end <= (1ull<<32) &&
           !(a < 0x84000000u && end > 0x80000000u) &&
           !(a < 0xf4000000u && end > 0xf0000000u);
}
}
