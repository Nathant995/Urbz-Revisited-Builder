#pragma once
#include <cstdint>

namespace display_options {
inline constexpr uint32_t max_scale = 8;
inline constexpr uint32_t recovery_scale = 4;
inline constexpr const char* scales[] = {
    "Legacy", "Native", "2x Native", "3x Native", "4x Native",
    "5x Native", "6x Native", "7x Native", "8x Native"
};
static_assert(sizeof(scales) / sizeof(scales[0]) == max_scale + 1);
constexpr uint32_t clamp_scale(uint32_t n) { return n > max_scale ? max_scale : n; }
constexpr uint32_t step_scale(uint32_t n, int direction) {
    const int count = int(max_scale) + 1;
    return uint32_t((int(clamp_scale(n)) + direction + count) % count);
}
constexpr uint32_t on_allocation_failure(uint32_t requested, float active) {
    // Never change Legacy or a different scale the user just selected.
    return requested > recovery_scale && active == float(requested) ? recovery_scale : requested;
}
enum class KeyAction { Ignore, Consume, Toggle };
constexpr KeyAction alt_enter(bool enter, bool alt, bool down, bool repeated) {
    if (!enter || !alt || !down) return KeyAction::Ignore;
    return repeated ? KeyAction::Consume : KeyAction::Toggle;
}

// A live Alt+Enter change supersedes an unsaved menu edit, never the other way round.
struct ModeEdit {
    bool current = false, draft = false;
    void reset(bool actual) { current = draft = actual; }
    void observe(bool actual) { if (actual != current) reset(actual); }
    bool changed() const { return draft != current; }
};
constexpr int row_count(bool desktop) { return desktop ? 18 : 17; }
constexpr int option_index(int row, bool desktop) {
    return desktop ? (row == 0 ? 17 : row - 1) : row;
}
}
