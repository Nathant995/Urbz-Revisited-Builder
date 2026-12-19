#if defined(XBE_UWP)
#include "uwp/host.h"
#include "app/app.h"
#include "core/input.h"
#include "core/diag.h"
#include "core/log.h"
#include "gpu/presentation.h"
#include <algorithm>
#include <windows.h>
#include <atomic>
#include <chrono>
#include <thread>
#include <stdexcept>
#include <string>
#include <vector>
#include <filesystem>

// These symbols belong to the SDK library. No fallback implementation is used.
namespace kernel {
bool Boot(std::vector<uint8_t>,const std::string&,const std::string&,const std::string&);
[[noreturn]] void Shutdown(int);
}
namespace logx {
void Init(const std::string&,const std::string&,bool);
void Flush();
}
namespace uwp {
std::filesystem::path InstallRoot();
std::filesystem::path LocalRoot();
void BeginUI();
}
namespace {
std::atomic<IUnknown*> surface{nullptr};
}
namespace app {
void* Window() { return surface.load(); }
int Instance() { return 0; }
std::filesystem::path ExeDir() { return uwp::InstallRoot(); }
std::recursive_mutex& UiLock() { static std::recursive_mutex gate; return gate; }
void Pace() {
    using Clock=std::chrono::steady_clock;
    thread_local auto deadline=Clock::now();
    thread_local uint32_t previous_cap=0;
    auto cap=Get().fps_cap;
    if (!uwp::CanPresent()) cap = cap ? std::min(cap, 30u) : 30u;
    auto now=Clock::now();
    if (!cap) { deadline=now; previous_cap=0; return; }
    auto period=std::chrono::nanoseconds(1000000000ull/cap);
    if (cap != previous_cap || now > deadline + period) deadline=now;
    deadline += period;
    previous_cap=cap;
    if (deadline > now) std::this_thread::sleep_until(deadline);
}
void ApplyDisplay() {
    // Borderless is the old default. Leave the system's launch state alone for old saves.
    auto mode = Get().display_mode;
    if (uwp::DesktopDisplay() && mode != DisplayMode::Borderless)
        uwp::RequestFullscreen(mode == DisplayMode::Fullscreen);
}
void OpenGameWindow(bool) {}
void SplashFirstFrame() {}
// This build runs the game directly, with no desktop launcher process.
bool HandingOver() { return false; }
void FinishHandover() {}
}
namespace {
class SdkHost final : public uwp::Client {
    bool booted=false;
    std::atomic<bool> stop_monitor{false};
    std::thread monitor;
    void StopMonitor() noexcept {
        stop_monitor.store(true);
        if (monitor.joinable()) monitor.join();
    }
public:
    ~SdkHost() override { StopMonitor(); }
    void Start(IUnknown* window,const uwp::State&) override {
        surface.store(window);
        const auto root=uwp::LocalRoot();
        std::filesystem::create_directories(root/"logs");
        std::filesystem::create_directories(root/"hdd");
        logx::Init((root/"logs").string(),app::kGame.log,false);
        LOGR("Urbz Revisited 0.9.8 UWP host");
        monitor = std::thread([this] {
            uint64_t last = 0;
            while (!stop_monitor.load()) {
                for (int i=0; i<10 && !stop_monitor.load(); ++i)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (stop_monitor.load()) break;
                auto frames = diag::completed_frames.load();
                LOGR("heartbeat: frames=%llu delta=%llu stage=%u visible=%d focus=%d dxgi=0x%08x",
                    (unsigned long long)frames, (unsigned long long)(frames-last),
                    diag::render_stage.load(), int(uwp::CanPresent()), int(uwp::HasFocus()), unsigned(uwp::SurfaceStatus()));
                LOGR("M6.3 progress: linear_signature_changes=%llu vblank_ticks=%llu completed_callbacks=%llu",
                    (unsigned long long)diag::linear_changes.exchange(0),
                    (unsigned long long)diag::vblank_ticks.exchange(0),
                    (unsigned long long)diag::vblank_callbacks.exchange(0));
                LOGR("Surface totals: accepted=%llu hidden=%llu busy=%llu occluded=%llu other=%llu no_target=%llu",
                    (unsigned long long)diag::presented.load(), (unsigned long long)diag::hidden.load(),
                    (unsigned long long)diag::busy.load(), (unsigned long long)diag::occluded.load(),
                    (unsigned long long)diag::other_results.load(), (unsigned long long)diag::missing_front.load());
                logx::Flush(); // batch routine reports once per heartbeat
                last = frames;
            }
        });
        app::Load();
        const auto& graphics = app::Get();
        LOGR("Graphics profile=%s output=%u native=%u aa=%u shader_cache=%d",
             graphics.xbox_profile ? "Xbox recovery" : "standard", graphics.output_preset,
             graphics.native_scale, graphics.post_aa, int(graphics.shader_disk_cache));
        if (!graphics.xbox_profile) app::ApplyDisplay();
        diag::perf_enabled.store(app::Get().graphics_perf_overlay);
        LOGR("M6.3 texture_coherency=%u", app::Get().texture_coherency);
        if(app::kGame.init) app::kGame.init();
        app::GameFiles game;
        if(!app::FindGame(game)) throw std::runtime_error("No matching package media");
        uwp::BeginUI();
        if(!kernel::Boot(std::move(game.xbe),"default.xbe",game.dir.string(),(root/"hdd").string()))
            throw std::runtime_error("Runtime boot failed");
        booted=true;
    }
    void Changed(const uwp::State& s) noexcept override {
        LOGR("lifecycle: visible=%d focus=%d suspended=%d closed=%d size=%ux%u", int(s.visible), int(s.focused), int(s.suspended), int(s.closed), s.width, s.height);
        if (booted && (s.suspended || s.closed)) {
            try { app::Save(); logx::Flush(); } catch (...) { OutputDebugStringA("State flush failed"); }
        }
    }
    void Stop() noexcept override {
        StopMonitor();
        if (booted) kernel::Shutdown(0);
        surface.store(nullptr);
    }
};
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
    try { SdkHost host; uwp::Run(host); return 0; }
    catch(const std::exception& e) { OutputDebugStringA(e.what()); return 1; }
    catch(...) { OutputDebugStringA("UWP startup failed"); return 2; }
}
#endif
