#include "uwp/host.h"
#include "core/input.h"
#include "audio/audio.h"
#include "gpu/core_window.h"
#include <atomic>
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

struct View : winrt::implements<View, IFrameworkView> {
    Client& client;
    State state{};
    bool running{};
    CoreWindow window{nullptr};
    DisplayInformation display{nullptr};
    CoreApplicationView source{nullptr};
    winrt::event_token activation{}, suspending{}, resuming{}, size{}, focus{}, visibility{}, close{}, dpi{}, back{}, keydown{}, keyup{};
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
