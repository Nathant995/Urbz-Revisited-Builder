#pragma once
#include <cstdint>
#include <cmath>
namespace uwp {
struct State {
    bool activated{}, focused{}, visible{}, suspended{}, closed{};
    uint32_t width{}, height{};
    bool drawable() const {
        return activated && visible && !suspended && !closed && width && height;
    }
    bool interactive() const { return drawable() && focused; }
    static uint32_t pixels(float dips, float dpi) {
        double value = double(dips)*dpi/96.0;
        if (!(dips>0 && dpi>0 && value<=UINT32_MAX)) return 0;
        return static_cast<uint32_t>(std::round(value));
    }
};
}
