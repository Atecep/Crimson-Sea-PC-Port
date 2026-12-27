// clang++ -std=c++20 -Isrc -Isdk/cross/runtime tests/ultrawide_display.cpp src/game/display_menu.cpp -o build/test-ultrawide
#include "app/app.h"
#include "game/display_menu.h"

#include <cassert>

namespace native_menus {
void RenderOverlayIcons() {}
}  // namespace native_menus

namespace app {
static Settings g_settings;
static Mode g_desktop{3440, 1440};
static int g_apply_calls = 0;
static int g_save_calls = 0;

Settings& Get() { return g_settings; }
Mode Desktop() { return g_desktop; }
Mode Output() {
    if (g_settings.width && g_settings.height) {
        return ResolutionForAspect({g_settings.width, g_settings.height}, g_settings.aspect_ratio);
    }
    return g_desktop;
}
bool Widescreen() {
    if (g_settings.aspect_ratio == "4:3") return false;
    if (g_settings.aspect_ratio == "16:9" || g_settings.aspect_ratio == "21:9") return true;
    const Mode m = Output();
    return m.width * 2 >= m.height * 3;
}
float TargetAspect() {
    if (g_settings.aspect_ratio == "4:3") return 4.0f / 3.0f;
    if (g_settings.aspect_ratio == "16:9") return 16.0f / 9.0f;
    if (g_settings.aspect_ratio == "21:9") return g_settings.ultrawide ? (21.0f / 9.0f) : (16.0f / 9.0f);
    if (!Widescreen()) return 4.0f / 3.0f;
    const Mode m = Output();
    const float a = m.height ? float(m.width) / float(m.height) : (16.0f / 9.0f);
    if (!g_settings.ultrawide || a < 16.0f / 9.0f) return 16.0f / 9.0f;
    return a;
}
void ApplyDisplay() { ++g_apply_calls; }
void Save() { ++g_save_calls; }
}  // namespace app

int main() {
    using app::Mode;
    using app::ResolutionForAspect;
    using app::UltrawideWidthForHeight;

    // Preset 21:9 widths.
    assert(UltrawideWidthForHeight(720) == 1680);
    assert(UltrawideWidthForHeight(1080) == 2560);
    assert(UltrawideWidthForHeight(1440) == 3440);
    assert(UltrawideWidthForHeight(2160) == 5120);
    assert(UltrawideWidthForHeight(900) == 0);

    // ResolutionForAspect switches cleanly across 4:3, 16:9, and 21:9.
    assert((ResolutionForAspect({2560, 1440}, "21:9").width == 3440));
    assert((ResolutionForAspect({3440, 1440}, "16:9").width == 2560));
    assert((ResolutionForAspect({3440, 1440}, "4:3").width == 1920));
    assert((ResolutionForAspect({1920, 1080}, "21:9").width == 2560));
    assert((ResolutionForAspect({2560, 1080}, "16:9").width == 1920));
    assert((ResolutionForAspect({3840, 2160}, "21:9").width == 5120));
    assert((ResolutionForAspect({5120, 2160}, "16:9").width == 3840));
    // Custom and Auto sizes remain untouched.
    assert((ResolutionForAspect({0, 0}, "21:9").width == 0));
    assert((ResolutionForAspect({3840, 1600}, "16:9").width == 3840));
    assert((ResolutionForAspect({3440, 1440}, "auto").width == 3440));

    // Monitor auto-detection.
    app::g_desktop = {3440, 1440};
    app::Get() = {};
    assert(display_menu::AspectOptionIndex(app::Get()) == 0);
    assert(display_menu::DesktopAspectIndex() == 2);
    assert(display_menu::EffectiveAspectIndex(app::Get()) == 2);

    app::g_desktop = {2560, 1080};
    assert(display_menu::DesktopAspectIndex() == 2);
    assert(display_menu::EffectiveAspectIndex(app::Get()) == 2);

    app::g_desktop = {5120, 2160};
    assert(display_menu::DesktopAspectIndex() == 2);
    assert(display_menu::EffectiveAspectIndex(app::Get()) == 2);

    app::g_desktop = {2560, 1440};
    assert(display_menu::DesktopAspectIndex() == 1);
    assert(display_menu::EffectiveAspectIndex(app::Get()) == 1);

    app::g_desktop = {1440, 1080};
    assert(display_menu::DesktopAspectIndex() == 0);
    assert(display_menu::EffectiveAspectIndex(app::Get()) == 0);

    // Explicit 21:9 selection persists 3440x1440, 2560x1080, 5120x2160.
    app::g_desktop = {2560, 1440};
    display_menu::ApplyAndPersist("21:9", 1080, app::DisplayMode::Borderless);
    assert(app::Get().aspect_ratio == "21:9" && app::Get().ultrawide);
    assert(app::Get().width == 2560 && app::Get().height == 1080);

    display_menu::ApplyAndPersist("21:9", 1440, app::DisplayMode::Windowed);
    assert(app::Get().width == 3440 && app::Get().height == 1440);
    assert(app::Get().display_mode == app::DisplayMode::Windowed);

    display_menu::ApplyAndPersist("21:9", 2160, app::DisplayMode::Fullscreen);
    assert(app::Get().width == 5120 && app::Get().height == 2160);
    assert(display_menu::EffectiveAspectIndex(app::Get()) == 2);
    assert(display_menu::AspectOptionIndex(app::Get()) == 3);

    // Display mode change preserves aspect_ratio and resolution.
    display_menu::SetDisplayMode(app::DisplayMode::Borderless);
    assert(app::Get().display_mode == app::DisplayMode::Borderless);
    assert(app::Get().aspect_ratio == "21:9");
    assert(app::Get().width == 5120 && app::Get().height == 2160);

    // Reverting to Auto detects the monitor aspect cleanly.
    display_menu::ApplyAndPersist("auto", 1440, app::DisplayMode::Borderless);
    assert(app::Get().aspect_ratio == "auto");
    assert(app::Get().width == 2560 && app::Get().height == 1440);
    assert(display_menu::EffectiveAspectIndex(app::Get()) == 1);

    // Preserving 4:3 and 16:9.
    display_menu::ApplyAndPersist("4:3", 1440, app::DisplayMode::Borderless);
    assert(app::Get().width == 1920 && app::Get().height == 1440);
    assert(display_menu::EffectiveAspectIndex(app::Get()) == 0);
    display_menu::ApplyAndPersist("16:9", 1440, app::DisplayMode::Borderless);
    assert(app::Get().width == 2560 && app::Get().height == 1440);
    assert(display_menu::EffectiveAspectIndex(app::Get()) == 1);

    // SetDisplayMode preserves auto 0x0.
    display_menu::ResetDefaults();
    assert(app::Get().aspect_ratio == "auto" && app::Get().ultrawide);
    assert(app::Get().width == 0 && app::Get().height == 0);
    display_menu::SetDisplayMode(app::DisplayMode::Windowed);
    assert(app::Get().aspect_ratio == "auto");
    assert(app::Get().width == 0 && app::Get().height == 0);
    assert(app::Get().display_mode == app::DisplayMode::Windowed);

    assert(app::g_apply_calls >= 6);
    assert(app::g_save_calls >= 6);
    return 0;
}
