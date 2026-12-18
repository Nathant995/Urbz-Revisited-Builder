#include "app/app.h"
#include "common/cheats.h"
#include "common/hud.h"
#include "core/input.h"
#include "core/diag.h"
extern const char kImageSha1[] = "5712b6a3e2eaaacfcae228cf6154ade499a0033c";
namespace {
void Overlay(double) {
    if (!hud::g_enabled) return;
    hud::State state;
    if (hud::Read(state)) hud::Draw(state);
    hud::Chat chat;
    if (hud::ReadChat(chat)) hud::DrawChat(chat);
}
void Controller(int port,input::Pad& pad) { if (port == 0) {
        static std::atomic<bool> held{false};
        const bool chord = pad.connected && (pad.buttons & 0xC0) == 0xC0;
        if (chord && !held.exchange(chord)) diag::perf_enabled.store(!diag::perf_enabled.load());
        if (!chord) held.store(false);
    }
    cheats::Pad(port,pad); }
}
const app::GameInfo app::kGame = {
    .title=L"The Urbz: Sims in the City", .short_title=L"The Urbz", .name=L"Urbz",
    .log="urbz", .settings="settings.toml", .splash=L"splash",
    .missing=L"No matching Xbox media found in assets.",
    .images={{"default.xbe","XboxHost"}}, .options={{"modern_hud",&hud::g_enabled,nullptr}},
    .load=nullptr,.save=nullptr,.init=nullptr,.loaded=nullptr,.window=nullptr,.message=nullptr,
    .ui=&Overlay,.pad=&Controller,.rumble=nullptr,.picture_top=16,.picture_height=448
};
