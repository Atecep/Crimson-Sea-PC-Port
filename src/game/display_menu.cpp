#include "game/display_menu.h"

#include <cstdint>
#include <algorithm>

#include "app/app.h"
#include "game/native_menus.h"

#if __has_include(<imgui.h>)
#include <imgui.h>
#define CS_HAS_IMGUI 1
#endif

namespace display_menu {

const app::DisplayMode kDisplayModes[kNumDisplayModes] = {
    app::DisplayMode::Windowed,
    app::DisplayMode::Borderless,
    app::DisplayMode::Fullscreen,
};
const char* const kDisplayModeLabels[kNumDisplayModes] = {"Windowed", "Borderless", "Fullscreen"};
const uint32_t kResHeights[kNumResHeights] = {720, 1080, 1440, 2160};
const char* const kResLabels[kNumResHeights] = {"720p", "1080p", "1440p", "2160p"};
const uint32_t kRenderScales[kNumRenderScales] = {50, 75, 100, 125, 150, 200};
const uint32_t kAnisoLevels[kNumAnisoLevels] = {0, 2, 4, 8, 16};
const char* const kAnisoLabels[kNumAnisoLevels] = {"Off", "2x", "4x", "8x", "16x"};

namespace {

bool s_fps_counter = false;

void RenderFpsOverlay(double fps) {
#ifdef CS_HAS_IMGUI
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float pad = 12.0f;
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - pad, vp->WorkPos.y + pad),
                            ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.55f);
    constexpr ImGuiWindowFlags kOverlayFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("##fps_overlay", nullptr, kOverlayFlags)) {
        ImGui::Text("%.1f FPS", fps);
    }
    ImGui::End();
#else
    (void)fps;
#endif
}

}  // namespace

bool& FpsCounterOption() {
    return s_fps_counter;
}

int EffectiveAspectIndex(const app::Settings& s) {
    if (s.aspect_ratio == "4:3") return 0;
    if (s.aspect_ratio == "16:9") return 1;
    return app::Widescreen() ? 1 : 0;
}

int EffectiveResolutionIndex(const app::Settings& s) {
    const uint32_t h = s.height ? s.height : app::Output().height;
    for (int i = 0; i < kNumResHeights; ++i) {
        if (h == kResHeights[i]) return i;
    }
    return -1;
}

void ApplyAndPersist(const char* aspect, uint32_t height, app::DisplayMode mode) {
    app::Settings& s = app::Get();
    s.aspect_ratio = aspect;
    s.display_mode = mode;
    if (height > 0) {
        const uint32_t w = (aspect[0] == '4') ? (height * 4 / 3) : (height * 16 / 9);
        const app::Mode resolved = app::ResolutionForAspect({w, height}, s.aspect_ratio);
        s.width = resolved.width;
        s.height = resolved.height;
    } else if (s.width && s.height) {
        const app::Mode resolved = app::ResolutionForAspect({s.width, s.height}, s.aspect_ratio);
        s.width = resolved.width;
        s.height = resolved.height;
    }
    app::ApplyDisplay();
    app::Save();
}

void SetVsync(bool enabled) {
    app::Get().vsync = enabled;
    app::Save();
}

void SetSmaa(bool enabled) {
    app::Get().smaa = enabled;
    app::Save();
}

void SetRenderScale(uint32_t percent) {
    app::Get().render_percent = percent;
    app::Save();
}

void SetAniso(uint32_t level) {
    app::Get().aniso = level;
    app::Save();
}

void SetSharpeningPercent(uint32_t percent) {
    app::Settings& s = app::Get();
    s.sharpening_percent = std::min(percent, 100u);
    app::Save();
}

void SetFpsCounter(bool enabled) {
    s_fps_counter = enabled;
    app::Save();
}

void ResetDefaults() {
    app::Settings& s = app::Get();
    s.display_mode = app::DisplayMode::Borderless;
    s.width = 0u;
    s.height = 0u;
    s.render_percent = 100u;
    s.fps_cap = 60u;
    s.vsync = true;
    s.sharpening_percent = 0u;
    s.smaa = false;
    s.aniso = 0u;
    s.aspect_ratio = "auto";
    s.ultrawide = true;
    s_fps_counter = false;
    app::ApplyDisplay();
    app::Save();
}

void RenderUi(double fps) {
    if (s_fps_counter) RenderFpsOverlay(fps);
    native_menus::RenderOverlayIcons();
}

}  // namespace display_menu
