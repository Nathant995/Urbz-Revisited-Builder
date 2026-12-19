#include "core/display_options.h"
#include "app/app.h"
#include <cassert>
#include <string_view>

using namespace display_options;
static_assert(max_scale == 8 && clamp_scale(9) == 8);
static_assert(step_scale(4, 1) == 5 && step_scale(8, 1) == 0 && step_scale(0, -1) == 8);
static_assert(alt_enter(true, true, true, false) == KeyAction::Toggle);
static_assert(alt_enter(true, true, true, true) == KeyAction::Consume);
static_assert(alt_enter(true, false, true, false) == KeyAction::Ignore);
static_assert(alt_enter(true, true, false, false) == KeyAction::Ignore);
static_assert(alt_enter(false, true, true, false) == KeyAction::Ignore);
static_assert(on_allocation_failure(0, 8) == 0);
static_assert(on_allocation_failure(6, 8) == 6);
static_assert(on_allocation_failure(2, 8) == 2);

int main() {
    app::Settings desktop, console;
    console.UseXboxProfile();
    assert(console.xbox_profile && console.native_scale == 1 && console.output_preset == 1);
    assert(!console.shader_disk_cache && !console.post_aa && console.hdr == "off");
    for (uint32_t saved = 0; saved <= recovery_scale; ++saved) {
        for (uint32_t high = recovery_scale + 1; high <= max_scale; ++high) {
            desktop.SetScale(high);
            assert(desktop.native_scale == high && !desktop.session_scale);
            console.SetScale(saved);
            assert(!console.session_scale && console.ActiveScale() == saved);
            console.SetScale(high);
            assert(console.ActiveScale() == high && console.native_scale == saved);
            console.session_scale = 0;
            assert(console.ActiveScale() == saved);
        }
    }
    console.SetScale(8);
    console.SetScale(2);
    assert(console.ActiveScale() == 2 && !console.session_scale);

    assert(std::string_view(scales[8]) == "8x Native");
    for (uint32_t i = 0; i <= max_scale; ++i) {
        assert(clamp_scale(i) == i);
        assert(step_scale(step_scale(i, 1), -1) == i);
        assert(on_allocation_failure(i, float(i)) == (i > 4 ? 4 : i));
    }
    for (int i = 0; i < 17; ++i) {
        assert(option_index(i, false) == i);
        assert(option_index(i + 1, true) == i);
    }
    assert(row_count(false) == 17 && row_count(true) == 18);
    assert(option_index(0, true) == 17);
    ModeEdit edit;
    edit.reset(false);
    edit.draft = true;
    edit.observe(false);
    assert(edit.changed());
    edit.reset(false); // Cancel and reopen.
    assert(!edit.draft && !edit.changed());
    edit.observe(true); // Alt+Enter while the menu is open.
    assert(edit.draft && !edit.changed());
    edit.draft = false;
    edit.observe(false);
    assert(!edit.changed() && !edit.draft);
}
