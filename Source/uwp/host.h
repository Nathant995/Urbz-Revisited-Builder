#pragma once
#include "uwp/state.h"
struct IUnknown;
namespace uwp {
// Run with CoreApplication on the application's startup thread. Callbacks are synchronous.
// The client owns its rendering worker and must quiesce it on suspension before returning.
struct Client {
    virtual ~Client() = default;
    virtual void Start(IUnknown* coreWindow, const State& initial) = 0;
    virtual void Changed(const State& state) noexcept = 0;
    virtual void Stop() noexcept = 0;
};
void Run(Client& client);
bool CanPresent() noexcept;
bool HasFocus() noexcept;
bool DesktopDisplay() noexcept;
bool IsFullscreen() noexcept;
bool DisplayChangeFailed() noexcept;
void RequestFullscreen(bool enabled) noexcept;
}
