// XInput 1.4. Preserve SDK port numbering, pad hooks and rumble filters.
#include "core/input.h"
#include "core/graphics_menu.h"
#include "app/app.h"
#include <mutex>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <xinput.h>

namespace input {
namespace {
std::mutex gate;
bool active = false;
constexpr bool valid(int i) { return i >= 0 && i < 4; }
Pad Convert(const XINPUT_GAMEPAD& s) {
    Pad p{};
    p.connected = true;
    p.buttons = s.wButtons & 0xff;
    constexpr WORD buttons[] = {XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X,
        XINPUT_GAMEPAD_Y, XINPUT_GAMEPAD_RIGHT_SHOULDER, XINPUT_GAMEPAD_LEFT_SHOULDER};
    for (int i = 0; i < 6; ++i) p.analog[i] = (s.wButtons & buttons[i]) ? 255 : 0;
    p.analog[6] = s.bLeftTrigger;
    p.analog[7] = s.bRightTrigger;
    p.lx = s.sThumbLX; p.ly = s.sThumbLY;
    p.rx = s.sThumbRX; p.ry = s.sThumbRY;
    return p;
}
}
void SetActive(bool enable) {
    std::lock_guard lock(gate);
    if (active && !enable) {
        XINPUT_VIBRATION stop{};
        for (DWORD i = 0; i < 4; ++i) XInputSetState(i, &stop);
    }
    active = enable;
}
void Init() { SetActive(true); }
Pad Poll(int port) {
    if (!valid(port)) return {};
    Pad result{};
    {
        std::lock_guard lock(gate);
        if (!active) return {};
        XINPUT_STATE state{};
        if (XInputGetState(DWORD(port), &state) == ERROR_SUCCESS) { result = Convert(state.Gamepad); if (port == 0 && graphics_menu::Feed(state.Gamepad.wButtons, state.Gamepad.bLeftTrigger)) { result = {}; result.connected = true; } }
    }
    if (app::kGame.pad) app::kGame.pad(port, result);
    return result;
}
void Rumble(int port, uint16_t left, uint16_t right) {
    if (!valid(port)) return;
    if (app::kGame.rumble) app::kGame.rumble(port, left, right);
    std::lock_guard lock(gate);
    if (!active) return;
    XINPUT_VIBRATION vibration{left, right};
    XInputSetState(DWORD(port), &vibration);
}
}
