#pragma once

#include <cstdint>

#include "app/app.h"

namespace display_menu {

inline constexpr int kNumDisplayModes = 3;
inline constexpr int kNumAspectOptions = 4;
inline constexpr int kNumResHeights = 4;
inline constexpr int kNumRenderScales = 6;
inline constexpr int kNumAnisoLevels = 5;

extern const app::DisplayMode kDisplayModes[kNumDisplayModes];
extern const char* const kDisplayModeLabels[kNumDisplayModes];
extern const char* const kAspectOptions[kNumAspectOptions];
extern const uint32_t kResHeights[kNumResHeights];
extern const char* const kResLabels[kNumResHeights];
extern const uint32_t kRenderScales[kNumRenderScales];
extern const uint32_t kAnisoLevels[kNumAnisoLevels];
extern const char* const kAnisoLabels[kNumAnisoLevels];

/// Returns the persistent toggle backing the `fps_counter` option in settings.toml.
bool& FpsCounterOption();

/// Presentation and graphics settings used by the native menus.
int AspectOptionIndex(const app::Settings& s);
int DesktopAspectIndex();
int EffectiveAspectIndex(const app::Settings& s);
int EffectiveResolutionIndex(const app::Settings& s);
uint32_t ResolutionWidthForAspect(uint32_t height, int aspect_idx);
void SetDisplayMode(app::DisplayMode mode);
void ApplyAndPersist(const char* aspect, uint32_t height, app::DisplayMode mode);
void SetVsync(bool enabled);
void SetSmaa(bool enabled);
void SetRenderScale(uint32_t percent);
void SetAniso(uint32_t level);
void SetSharpeningPercent(uint32_t percent);
void SetFpsCounter(bool enabled);
void ResetDefaults();

/// Draws the optional FPS counter and native binding icons.
void RenderUi(double fps);

}  // namespace display_menu
