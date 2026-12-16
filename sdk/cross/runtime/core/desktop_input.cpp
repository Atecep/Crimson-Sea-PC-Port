#include "core/desktop_input.h"
#include "core/log.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdlib>
#include <mutex>

namespace input {
namespace {
std::mutex lock;
constexpr int key_count = SDL_SCANCODE_COUNT;
constexpr int mouse_count = SDL_BUTTON_X2;
struct Control {
    bool down = false;
    bool pressed = false;
};
std::array<Control, key_count + mouse_count> controls{};
DesktopBindings bindings{
    {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
     SDL_SCANCODE_ESCAPE, SDL_SCANCODE_BACKSPACE},
    {SDL_SCANCODE_RETURN, SDL_SCANCODE_SPACE, SDL_SCANCODE_X, SDL_SCANCODE_Y,
     SDL_SCANCODE_E, SDL_SCANCODE_Q, -SDL_BUTTON_RIGHT, -SDL_BUTTON_LEFT},
    {SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D},
};
bool focused = false;
bool captured = false;
bool request_capture = false;
float mouse_x = 0;
float mouse_y = 0;
float mouse_wheel_y = 0;

Control* FindControl(int binding) {
    if (binding > 0 && binding < key_count) return &controls[binding];
    if (binding < 0 && binding >= -mouse_count) return &controls[key_count - binding - 1];
    return nullptr;
}

void ResetState() {
    controls.fill({});
    mouse_x = mouse_y = 0;
    mouse_wheel_y = 0;
}

void Update(int binding, bool down) {
    if (auto* control = FindControl(binding)) {
        control->pressed |= down && !control->down;
        control->down = down;
    }
}
}  // namespace

void SetDesktopBindings(const DesktopBindings& value) {
    std::lock_guard guard(lock);
    bindings = value;
    ResetState();
}

void SetRelativeMouseRequested(bool enabled) {
    std::lock_guard guard(lock);
    request_capture = enabled;
}

void DesktopEvent(const SDL_Event& e) {
    std::lock_guard guard(lock);
    switch (e.type) {
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        focused = true;
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        focused = false;
        ResetState();
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (focused && !e.key.repeat &&
            !(e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT)))
            Update(e.key.scancode, e.key.down);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (focused && e.button.which != SDL_TOUCH_MOUSEID) Update(-e.button.button, e.button.down);
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (focused && captured && e.motion.which != SDL_TOUCH_MOUSEID) {
            mouse_x += e.motion.xrel;
            mouse_y += e.motion.yrel;
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (focused && e.wheel.which != SDL_TOUCH_MOUSEID) {
            mouse_wheel_y += e.wheel.y;
        }
        break;
    }
}

void DesktopTick(SDL_Window* window) {
    std::lock_guard guard(lock);
    focused = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const bool want = focused && request_capture;
    if (want != captured && SDL_SetWindowRelativeMouseMode(window, want)) {
        captured = want;
        ResetState();
    }
}

bool ConsumeMouseDelta(float& dx, float& dy) {
    bool active;
    {
        std::lock_guard guard(lock);
        dx = mouse_x;
        dy = mouse_y;
        mouse_x = mouse_y = 0;
        active = focused && captured;
    }
    static const bool trace = std::getenv("XBE_MOUSE_TRACE") != nullptr;
    if (trace && active && (dx != 0 || dy != 0))
        LOGR("desktop input: relative delta %.2f %.2f", dx, dy);
    return active;
}

float ConsumeMouseWheel() {
    std::lock_guard guard(lock);
    const float w = mouse_wheel_y;
    mouse_wheel_y = 0;
    return focused ? w : 0.0f;
}

bool ControlActive(int binding, bool consume_press) {
    std::lock_guard guard(lock);
    if (!focused) return false;
    Control* control = FindControl(binding);
    if (!control) return false;
    const bool active = control->down || (consume_press && control->pressed);
    if (consume_press) control->pressed = false;
    return active;
}

void PreferController() {
    std::lock_guard guard(lock);
    ResetState();
}

Pad DesktopPad() {
    std::lock_guard guard(lock);
    Pad pad{.connected = true};
    if (!focused) return pad;
    const auto held = [](int binding, bool pulse = true) {
        const auto* control = FindControl(binding);
        return control && (control->down || (pulse && control->pressed));
    };
    for (size_t i = 0; i < bindings.buttons.size(); ++i)
        if (held(bindings.buttons[i])) pad.buttons |= uint16_t(1u << i);
    for (size_t i = 0; i < bindings.analog.size(); ++i)
        if (held(bindings.analog[i])) pad.analog[i] = 255;
    const int x = int(held(bindings.left_stick[3], false)) - int(held(bindings.left_stick[2], false));
    const int y = int(held(bindings.left_stick[0], false)) - int(held(bindings.left_stick[1], false));
    const int magnitude = x && y ? 23170 : 32767;
    pad.lx = int16_t(x * magnitude);
    pad.ly = int16_t(y * magnitude);
    auto clear_pressed = [](int binding) {
        if (auto* control = FindControl(binding)) control->pressed = false;
    };
    for (int b : bindings.buttons) clear_pressed(b);
    for (int b : bindings.analog) clear_pressed(b);
    for (int b : bindings.left_stick) clear_pressed(b);
    return pad;
}

}  // namespace input
