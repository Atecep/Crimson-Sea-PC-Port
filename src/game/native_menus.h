#pragma once

namespace native_menus {

// Resets any transient native menu state.
void Reset();
bool IsCapturingInput();
void RenderOverlayIcons();

}  // namespace native_menus
