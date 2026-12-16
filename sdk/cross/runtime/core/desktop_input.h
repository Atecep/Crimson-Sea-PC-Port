#pragma once
#include "core/input.h"
#include <array>

union SDL_Event;
struct SDL_Window;

namespace input {

// Positive bindings are SDL scancodes. Negative values are SDL mouse buttons.
// Binding zero leaves a control unmapped. Pad button order follows input::Pad.
struct DesktopBindings {
    std::array<int, 8> buttons{};
    std::array<int, 8> analog{};
    std::array<int, 4> left_stick{};  // up, down, left, right
};

void SetDesktopBindings(const DesktopBindings& bindings);
void SetRelativeMouseRequested(bool enabled);
bool ConsumeMouseDelta(float& dx, float& dy);
float ConsumeMouseWheel();
bool ControlActive(int binding, bool consume_press = true);
void DesktopEvent(const SDL_Event& event);
void DesktopTick(SDL_Window* window);
void PreferController();
Pad DesktopPad();

}  // namespace input
