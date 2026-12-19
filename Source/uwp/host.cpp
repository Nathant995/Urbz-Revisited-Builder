#include "uwp/host.h"
#include "core/input.h"
#include "audio/audio.h"
#include "gpu/core_window.h"
#include <atomic>
#include <mutex>
#include "app/app.h"
#include "core/display_options.h"
#include "core/log.h"
#include <winrt/Windows.System.Profile.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.System.h>
namespace uwp {
using namespace winrt;
using namespace winrt::Windows::ApplicationModel;
using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::Graphics::Display;
using namespace winrt::Windows::UI::Core;
static std::atomic<bool> drawable{false};
static std::atomic<bool> focused{false};
bool CanPresent() noexcept { return drawable.load(); }
bool HasFocus() noexcept { return focused.load(); }

namespace {
using winrt::Windows::UI::ViewManagement::ApplicationView;
std::atomic<bool> desktop{false}, fullscreen{false}, modeFailure{false};
std::mutex dispatcherLock;
CoreDispatcher displayDispatcher{nullptr};

// Only the view thread touches ApplicationView. Persist the state Windows accepted.
void RecordMode(bool active, bool explicitRequest) {
    bool changed = fullscreen.exchange(active) != active;
    if (!changed && !explicitRequest) return;
    if (changed) modeFailure = false;
    std::lock_guard lock(app::UiLock());
    auto& saved = app::Get().display_mode;
    auto mode = active ? app::DisplayMode::Fullscreen : app::DisplayMode::Windowed;
    if (saved != mode) {
        saved = mode;
        app::Save();
    }
}

void ChangeMode(bool requested) noexcept {
    if (!desktop.load()) return;
    try {
        auto view = ApplicationView::GetForCurrentView();
        if (view.IsFullScreenMode() != requested) {
            if (requested) (void)view.TryEnterFullScreenMode();
            else view.ExitFullScreenMode();
        }
        bool actual = view.IsFullScreenMode();
        RecordMode(actual, true);
        modeFailure = actual != requested;
        LOGR("Windows display mode: requested=%d fullscreen=%d", int(requested), int(actual));
    } catch (...) {
        modeFailure = true;
        LOGR("Windows display mode request failed");
    }
}
}
bool DesktopDisplay() noexcept { return desktop.load(); }
bool IsFullscreen() noexcept { return fullscreen.load(); }
bool DisplayChangeFailed() noexcept { return modeFailure.load(); }

void RequestFullscreen(bool enabled) noexcept {
    if (!desktop.load()) return;
    try {
        CoreDispatcher dispatcher{nullptr};
        {
            std::lock_guard lock(dispatcherLock);
            dispatcher = displayDispatcher;
        }
        if (!dispatcher) return;
        if (dispatcher.HasThreadAccess()) ChangeMode(enabled);
        else {
            // Do not wait on the UI thread from inside the renderer's UI lock.
            (void)dispatcher.RunAsync(CoreDispatcherPriority::Normal, [enabled] { ChangeMode(enabled); });
        }
    } catch (...) {
        modeFailure = true;
        LOGR("Could not dispatch Windows display mode request");
    }
}

struct View : winrt::implements<View, IFrameworkView> {
    Client& client;
    State state{};
    bool running{};
    CoreWindow window{nullptr};
    DisplayInformation display{nullptr};
    CoreApplicationView source{nullptr};
    winrt::event_token activation{}, suspending{}, resuming{}, size{}, focus{}, visibility{}, close{}, dpi{}, back{}, keydown{}, keyup{};
    winrt::event_token accelerator{};
    bool acceleratorAttached = false;
    SystemNavigationManager navigation{nullptr};
    explicit View(Client& c) : client(c) {}
    void Publish() noexcept {
        if (state.closed || !state.drawable()) drawable = false;
        SetPixels(state.width,state.height);
        bool on = state.interactive();
        input::SetActive(on);
        focused.store(state.focused);
        // Keep the audio clock moving when a visible window merely loses focus.
        audio::SetOutputActive(state.drawable());
        if (running) client.Changed(state);
        drawable = running && state.drawable();
    }
    void Measure() {
        if (running && desktop.load()) {
            try { RecordMode(ApplicationView::GetForCurrentView().IsFullScreenMode(), false); }
            catch (...) { modeFailure = true; }
        }
        auto bounds = window.Bounds();
        auto scale = display.LogicalDpi();
        state.width = State::pixels(bounds.Width,scale);
        state.height = State::pixels(bounds.Height,scale);
        state.visible = window.Visible();
        Publish();
    }
    void Initialize(CoreApplicationView const& view) {
        source = view;
        activation = source.Activated([this](auto const&, auto const&) {
            if(state.closed) return;
            state.activated = true;
            window.Activate();
            Measure();
        });
        suspending = CoreApplication::Suspending([this](auto const&, SuspendingEventArgs const& args) {
            auto deferral = args.SuspendingOperation().GetDeferral();
            state.suspended = true;
            Publish();
            deferral.Complete();
        });
        resuming = CoreApplication::Resuming([this](auto const&, auto const&) {
            auto weak = get_weak();
            window.Dispatcher().RunAsync(CoreDispatcherPriority::High, [weak] {
                if (auto self = weak.get()) {
                    if (!self->window || self->state.closed) return;
                    self->state.suspended = false;
                    self->Measure();
                }
            });
        });
    }
    void SetWindow(CoreWindow const& w) {
        window = w;
        // Xbox owns its display mode. Only register desktop accelerators on Windows PCs.
        try {
            using winrt::Windows::System::Profile::AnalyticsInfo;
            const auto family = AnalyticsInfo::VersionInfo().DeviceFamily();
            if (family == L"Windows.Xbox") app::Get().UseXboxProfile();
            if (family == L"Windows.Desktop") {
                auto dispatcher = window.Dispatcher();
                fullscreen = ApplicationView::GetForCurrentView().IsFullScreenMode();
                accelerator = dispatcher.AcceleratorKeyActivated(
                    [this](auto const&, AcceleratorKeyEventArgs const& e) {
                        if (!running || state.closed) return;
                        using namespace display_options;
                        const auto kind = e.EventType();
                        const auto status = e.KeyStatus();
                        const auto action = alt_enter(
                            e.VirtualKey() == winrt::Windows::System::VirtualKey::Enter,
                            status.IsMenuKeyDown,
                            kind == CoreAcceleratorKeyEventType::SystemKeyDown ||
                            kind == CoreAcceleratorKeyEventType::KeyDown, status.WasKeyDown);
                        if (action == KeyAction::Ignore) return;
                        e.Handled(true);
                        if (action == KeyAction::Toggle) ChangeMode(!IsFullscreen());
                    });
                acceleratorAttached = true;
                std::lock_guard lock(dispatcherLock);
                displayDispatcher = dispatcher;
                desktop = true;
            }
        } catch (...) { desktop = false; }
        // Xbox B is also a system Back gesture. Consume navigation, not XInput.
        navigation = SystemNavigationManager::GetForCurrentView();
        back = navigation.BackRequested([](auto const&, BackRequestedEventArgs const& e) { e.Handled(true); });
        keydown = window.KeyDown([](auto const&, KeyEventArgs const& e) {
            if (e.VirtualKey() == winrt::Windows::System::VirtualKey::GamepadB) e.Handled(true);
        });
        keyup = window.KeyUp([](auto const&, KeyEventArgs const& e) {
            if (e.VirtualKey() == winrt::Windows::System::VirtualKey::GamepadB) e.Handled(true);
        });
        display = DisplayInformation::GetForCurrentView();
        size = window.SizeChanged([this](auto const&,auto const&) { Measure(); });
        dpi = display.DpiChanged([this](auto const&,auto const&) { Measure(); });
        focus = window.Activated([this](auto const&,WindowActivatedEventArgs const& e) {
            state.focused = e.WindowActivationState()!=CoreWindowActivationState::Deactivated;
            Publish();
        });
        visibility = window.VisibilityChanged([this](auto const&,VisibilityChangedEventArgs const& e) {
            state.visible = e.Visible();
            Publish();
        });
        close = window.Closed([this](auto const&,auto const&) { state.closed = true; Publish(); });
        Measure();
    }
    void Load(hstring const&) {}
    void Run() {
        auto dispatcher = window.Dispatcher();
        try {
            while (!state.closed) {
                if (!running && state.drawable()) {
                    running = true;
                    client.Start(reinterpret_cast<::IUnknown*>(get_abi(window)),state);
                    Publish();
                }
                dispatcher.ProcessEvents(CoreProcessEventsOption::ProcessOneAndAllPending);
            }
        } catch (...) { Shutdown(); throw; }
        Shutdown();
    }
    void Shutdown() noexcept {
        desktop = false;
        {
            std::lock_guard lock(dispatcherLock);
            displayDispatcher = nullptr;
        }
        state.closed = true;
        if (running) {
            Publish();
            audio::StopOutput();
            client.Stop();
            running = false;
        } else {
            input::SetActive(false);
            audio::SetOutputActive(false);
        }
        SetPixels(0,0);
    }
    void Uninitialize() {
        Shutdown();
        CoreApplication::Suspending(suspending);
        CoreApplication::Resuming(resuming);
        source.Activated(activation);
        display.DpiChanged(dpi);
        if (navigation) navigation.BackRequested(back);
        if (acceleratorAttached) window.Dispatcher().AcceleratorKeyActivated(accelerator);
        window.KeyDown(keydown);
        window.KeyUp(keyup);
        navigation = nullptr;
        window.Activated(focus);
        window.SizeChanged(size);
        window.VisibilityChanged(visibility);
        window.Closed(close);
        window = nullptr;
        display = nullptr;
        source = nullptr;
    }
};
struct ViewSource : winrt::implements<ViewSource, IFrameworkViewSource> {
    Client& client;
    explicit ViewSource(Client& c) : client(c) {}
    IFrameworkView CreateView() { return winrt::make<View>(client); }
};
void Run(Client& client) {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    try { CoreApplication::Run(winrt::make<ViewSource>(client)); }
    catch (...) { winrt::uninit_apartment(); throw; }
    winrt::uninit_apartment();
}
}

#include <filesystem>
#include <winrt/Windows.Storage.h>
namespace uwp {
std::filesystem::path InstallRoot() {
    return std::filesystem::path(winrt::Windows::ApplicationModel::Package::Current().InstalledLocation().Path().c_str());
}
std::filesystem::path LocalRoot() {
    return std::filesystem::path(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path().c_str());
}
}
