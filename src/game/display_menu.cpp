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
const char* const kAspectOptions[kNumAspectOptions] = {"auto", "4:3", "16:9", "21:9"};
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

namespace {

constexpr float kUltrawideAspectThreshold = 2.1f;

int AspectIndexForRatio(uint32_t width, uint32_t height) {
    if (!height) return 1;
    if (width * 2u < height * 3u) return 0;
    const float aspect = float(width) / float(height);
    return (aspect >= kUltrawideAspectThreshold) ? 2 : 1;
}

}  // namespace

int AspectOptionIndex(const app::Settings& s) {
    if (s.aspect_ratio == "4:3") return 1;
    if (s.aspect_ratio == "16:9") return 2;
    if (s.aspect_ratio == "21:9") return 3;
    return 0;
}

int DesktopAspectIndex() {
    const app::Mode desktop = app::Desktop();
    return AspectIndexForRatio(desktop.width, desktop.height);
}

int EffectiveAspectIndex(const app::Settings& s) {
    if (s.aspect_ratio == "4:3") return 0;
    if (s.aspect_ratio == "16:9") return 1;
    if (s.aspect_ratio == "21:9") return 2;
    if (!app::Widescreen()) return 0;
    return (app::TargetAspect() >= kUltrawideAspectThreshold) ? 2 : 1;
}

int EffectiveResolutionIndex(const app::Settings& s) {
    const uint32_t h = s.height ? s.height : app::Output().height;
    for (int i = 0; i < kNumResHeights; ++i) {
        if (h == kResHeights[i]) return i;
    }
    return -1;
}

uint32_t ResolutionWidthForAspect(uint32_t height, int aspect_idx) {
    if (aspect_idx == 0) return height * 4u / 3u;
    if (aspect_idx == 2) {
        const uint32_t preset = app::UltrawideWidthForHeight(height);
        return preset ? preset : (height * 21u / 9u);
    }
    return height * 16u / 9u;
}

void SetDisplayMode(app::DisplayMode mode) {
    app::Get().display_mode = mode;
    app::ApplyDisplay();
    app::Save();
}

void ApplyAndPersist(const char* aspect, uint32_t height, app::DisplayMode mode) {
    app::Settings& s = app::Get();
    const std::string_view ar = aspect ? std::string_view(aspect) : std::string_view("auto");
    s.aspect_ratio = std::string(ar);
    if (ar == "21:9" || ar == "auto") s.ultrawide = true;
    s.display_mode = mode;
    if (height > 0) {
        int aspect_idx = DesktopAspectIndex();
        if (ar == "4:3") aspect_idx = 0;
        else if (ar == "16:9") aspect_idx = 1;
        else if (ar == "21:9") aspect_idx = 2;
        const uint32_t w = ResolutionWidthForAspect(height, aspect_idx);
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
