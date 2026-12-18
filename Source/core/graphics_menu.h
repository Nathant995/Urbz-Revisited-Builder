#pragma once
#include <atomic>
#include <cstdint>
namespace graphics_menu {
inline std::atomic<bool> open{false};
inline std::atomic<uint32_t> events{0};
// XInput digital bits, plus synthetic open event. Single producer under input gate.
inline constexpr uint32_t toggle=0x10000;
inline bool Feed(uint16_t buttons, uint8_t lt) {
    static uint16_t previous=0;
    static bool chord_before=false, swallow=false;
    bool chord=lt>=128 && (buttons&0x80);
    bool was=open.load();
    if(chord && !chord_before && !was) { events.fetch_or(toggle); open=true; }
    if(open.load()) { events.fetch_or(uint32_t(buttons & ~previous) & 0xF00F); swallow=true; }
    previous=buttons; chord_before=chord;
    if(!open.load() && !buttons && lt<32) swallow=false;
    return open.load() || swallow;
}
}
