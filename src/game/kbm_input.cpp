#include "game/kbm_input.h"

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#include "game/key_bindings.h"
#include "game/tutorial_text.h"
#include "game/controller_bindings.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <toml++/toml.hpp>

#include "app/app.h"
#include "core/desktop_input.h"
#include "core/input.h"
#include "game/native_menus.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

X86_EXTERN_FUNC(__imp__sub_000125A0);
X86_EXTERN_FUNC(__imp__sub_000EEC00);
X86_EXTERN_FUNC(__imp__sub_0028F020);
X86_EXTERN_FUNC(__imp__sub_000F7DF0);
X86_EXTERN_FUNC(__imp__sub_0028FB50);

namespace kbm_input {
namespace {

using Clock = std::chrono::steady_clock;

uint32_t s_sens_x = 100;
uint32_t s_sens_y = 100;
bool s_invert_x = false;
bool s_invert_y = false;

uint32_t s_ctrl_sens_x = 100;
uint32_t s_ctrl_sens_y = 100;
bool s_ctrl_invert_x = false;
bool s_ctrl_invert_y = false;

std::atomic_bool s_modern_scheme{false};

std::atomic_bool s_in_gameplay{false};
std::atomic_bool s_paused{false};
bool s_player_dispatched = false;
std::atomic_bool s_player_control{false};
std::atomic_uint32_t s_tutorial_cells{0};
bool s_tutorial_drawn = false;
bool s_dialog_dispatched = false;
std::atomic_bool s_in_dialog{false};
bool s_press_start_dispatched = false;
std::atomic_bool s_in_press_start{false};
bool s_swallow_until_release = false;

bool AnyConventionalKeyHeld() {
    for (int sc = SDL_SCANCODE_A; sc <= SDL_SCANCODE_SLASH; ++sc) {
        if (input::ControlActive(sc, false)) return true;
    }
    for (int sc = SDL_SCANCODE_RIGHT; sc <= SDL_SCANCODE_UP; ++sc) {
        if (input::ControlActive(sc, false)) return true;
    }
    for (int sc = SDL_SCANCODE_KP_DIVIDE; sc <= SDL_SCANCODE_KP_PERIOD; ++sc) {
        if (input::ControlActive(sc, false)) return true;
    }
    return false;
}
bool s_manual_aim = false;
std::atomic_bool s_controller_override{false};
input::Pad s_physical_sample{};
bool s_prev_r3 = false;

float s_mouse_rx = 0.0f;
float s_mouse_ry = 0.0f;
bool s_mouse_active = false;
Clock::time_point s_last_mouse_move{};

float s_modern_yaw_delta = 0.0f;
float s_modern_pitch_delta = 0.0f;
bool s_modern_recenter = false;
bool s_modern_lockon_toggled = false;
bool s_prev_lockon_toggle_btn = false;
bool s_prev_target_tab = false;
bool s_route_interaction = false;
bool s_interact_down = false;
bool s_interact_pressed = false;
uint32_t s_modern_lockon_target = 0;
bool s_modern_lockon_camera_follow = false;

int32_t s_wheel_pulse_dir = 0;

bool s_reacquire_lock = false;

void ResetModernLockOn() {
    s_reacquire_lock = false;
    s_modern_lockon_toggled = false;
    s_prev_lockon_toggle_btn = false;
    s_modern_lockon_target = 0;
}

void StepModernLockOnToggle(bool toggleDown, bool manualAim) {
    if (manualAim) {
        s_prev_lockon_toggle_btn = toggleDown;
        return;
    }
    const bool pressed = toggleDown && !s_prev_lockon_toggle_btn;
    s_prev_lockon_toggle_btn = toggleDown;
    if (pressed) {
        s_reacquire_lock = false;
        s_modern_lockon_toggled = !s_modern_lockon_toggled;
        s_modern_lockon_target = 0;
    }
}

bool ModernGameplay() {
    return s_modern_scheme && s_in_gameplay && !s_paused;
}

// The original aim state tests held LT + RT. Suspend the orbit and keep
// the lock request, but never follow a stale enemy while leaving aim.
bool ModernManualAim(uint8_t lt, bool toggleDown) {
    s_manual_aim = lt > 24;
    if (!s_manual_aim) return false;
    StepModernLockOnToggle(toggleDown, true);
    s_reacquire_lock = s_modern_lockon_toggled;
    s_modern_lockon_target = 0;
    return true;
}

void UpdateCaptureState() {
    if (!kernel::g_base) {
        input::SetRelativeMouseRequested(false);
        return;
    }
    const bool world_active = kernel::R32(0x005C1790u) != 0u;
    const bool want_capture = world_active && !InMenuContext() && !s_in_dialog.load();
    input::SetRelativeMouseRequested(want_capture);
}

// FB50 zeros both components when neither exceeds 40%. For custom
// thresholds reconstruct its normalized pair from the unfiltered sample.
// Do not rescale movement: the native gait uses the original magnitude.
void OverrideNativeStick(uint32_t obj, bool right) {
    const int percent = controller_bindings::Deadzone(right);
    if (percent < 0 || !s_physical_sample.connected) return;
    const uint32_t raw = kernel::R32(obj + (right ? 0x12u : 0x0Eu));
    const int16_t x = static_cast<int16_t>(raw);
    const int16_t y = static_cast<int16_t>(raw >> 16);
    if (x != (right ? s_physical_sample.rx : s_physical_sample.lx) ||
        y != (right ? s_physical_sample.ry : s_physical_sample.ly)) return;
    const float fx = (x + 0.5f) / 32767.5f;
    const float fy = (y + 0.5f) / 32767.5f;
    const bool active = std::max(std::abs(fx), std::abs(fy)) >
                        std::max(percent / 100.0f, 0.5f / 32767.5f);
    const uint32_t out = obj + (right ? 0x24u : 0x1Cu);
    kernel::W32(out, std::bit_cast<uint32_t>(active ? fx : 0.0f));
    kernel::W32(out + 4, std::bit_cast<uint32_t>(active ? fy : 0.0f));
}

float ApplyPadDeadzone(int16_t raw) {
    const int percent = controller_bindings::Deadzone(true);
    const float deadzone = percent < 0 ? 7800.0f / 32767.0f : percent / 100.0f;
    if (raw == -1) return 0.0f; // SDL's inverted Y at rest
    const float v = std::clamp(static_cast<float>(raw) / 32767.0f, -1.0f, 1.0f);
    const float av = std::fabs(v);
    if (av <= deadzone) return 0.0f;
    const float scaled = (av - deadzone) / (1.0f - deadzone);
    return (v < 0.0f) ? -scaled : scaled;
}

}  // namespace

uint32_t& MouseSensitivityX() { return s_sens_x; }
uint32_t& MouseSensitivityY() { return s_sens_y; }
bool& MouseInvertX() { return s_invert_x; }
bool& MouseInvertY() { return s_invert_y; }

uint32_t& CtrlSensitivityX() { return s_ctrl_sens_x; }
uint32_t& CtrlSensitivityY() { return s_ctrl_sens_y; }
bool& CtrlInvertX() { return s_ctrl_invert_x; }
bool& CtrlInvertY() { return s_ctrl_invert_y; }

bool IsModernScheme() { return s_modern_scheme; }

void NotePlayerDispatch() { s_player_dispatched = true; }
bool InMessageContext() { return !InMenuContext() && (s_in_dialog.load() || !s_player_control.load()); }

uint32_t TutorialCells() {
    return s_in_gameplay && !s_paused ? s_tutorial_cells.load(std::memory_order_relaxed) : 0;
}

bool UsingController() { return s_controller_override; }
bool InMenuContext() {
    return !s_in_gameplay || s_paused || (!s_player_control.load() && !s_in_dialog.load());
}
void SetModernScheme(bool modern) {
    if (s_modern_scheme == modern) return;
    s_modern_scheme = modern;
    ResetModernLockOn();
    Init();
}

void ResetDefaults() {
    s_sens_x = 100u;
    s_sens_y = 100u;
    s_invert_x = false;
    s_invert_y = false;
    s_ctrl_sens_x = 100u;
    s_ctrl_sens_y = 100u;
    s_ctrl_invert_x = false;
    s_ctrl_invert_y = false;
    s_modern_lockon_camera_follow = false;
    SetModernScheme(false);
}

bool IsModernCameraActive() {
    return ModernGameplay() && !s_manual_aim;
}

bool IsModernManualAimActive() {
    return ModernGameplay() && s_manual_aim;
}

void ConsumeModernCameraInput(float& yawDelta, float& pitchDelta, bool& recenter) {
    yawDelta = s_modern_yaw_delta;
    pitchDelta = s_modern_pitch_delta;
    recenter = s_modern_recenter;
    s_modern_yaw_delta = 0.0f;
    s_modern_pitch_delta = 0.0f;
    s_modern_recenter = false;
}

bool IsModernLockOnActive() {
    return IsModernCameraActive() && s_modern_lockon_toggled;
}

uint32_t ModernLockOnTarget() { return s_modern_lockon_target; }

bool IsModernLockOnCameraFollow() { return s_modern_lockon_camera_follow; }
void SetModernLockOnCameraFollow(bool follow) { s_modern_lockon_camera_follow = follow; }

bool IsModernLockOnPending() { return s_reacquire_lock; }

void UpdateModernLockOnTarget(uint32_t target, bool attempted) {
    if (!s_modern_lockon_toggled) return;
    if (!target && attempted) s_modern_lockon_toggled = false;
    s_reacquire_lock = s_modern_lockon_toggled && !target &&
                       (s_reacquire_lock || s_modern_lockon_target);
    s_modern_lockon_target = target;
}

void AcceptModernLockOnCycle(uint32_t before, uint32_t after) {
    if (s_modern_lockon_toggled && s_modern_lockon_target == before && after) {
        s_modern_lockon_target = after;
    }
}

void LoadSettings(const void* toml_table) {
    bindings::Load(toml_table);
    controller_bindings::Load(toml_table);
    s_modern_scheme = false;
    if (toml_table) {
        const auto& table = *static_cast<const toml::table*>(toml_table);
        if (const auto scheme = table["control_scheme"].value_exact<std::string_view>()) {
            s_modern_scheme = (*scheme == "modern");
        }
        if (const auto lockCam = table["lockon_camera"].value_exact<std::string_view>()) {
            s_modern_lockon_camera_follow = (*lockCam == "follow");
        }
    }
    s_sens_x = std::clamp(s_sens_x, 10u, 300u);
    s_sens_y = std::clamp(s_sens_y, 10u, 300u);
    s_ctrl_sens_x = std::clamp(s_ctrl_sens_x, 10u, 300u);
    s_ctrl_sens_y = std::clamp(s_ctrl_sens_y, 10u, 300u);
}

void SaveSettings(void* toml_table) {
    if (!toml_table) return;
    bindings::Save(toml_table);
    controller_bindings::Save(toml_table);
    auto& table = *static_cast<toml::table*>(toml_table);
    table.insert_or_assign("control_scheme", s_modern_scheme ? "modern" : "classic");
    table.insert_or_assign("lockon_camera", s_modern_lockon_camera_follow ? "follow" : "free");
}

static void TranslatePad(int port, input::Pad& pad, input::MovieControls& controls, bool replay);

void Init() {
    input::SetMovieTranslator(TranslatePad);
    // Resolve both slots together before translating Modern controller actions.
    input::SetDesktopBindings({});
    UpdateCaptureState();
}

static float ControllerAxis(int16_t raw, uint32_t sensitivity, bool inverted) {
    return ApplyPadDeadzone(raw) * (static_cast<float>(sensitivity) / 100.0f) *
           (inverted ? -1.0f : 1.0f);
}

static void AccumulateModernStick(int16_t rx, int16_t ry) {
    const float rx_norm = ApplyPadDeadzone(rx);
    const float ry_norm = ApplyPadDeadzone(ry);
    const float cx = (static_cast<float>(s_ctrl_sens_x) / 100.0f) * (s_ctrl_invert_x ? -1.0f : 1.0f);
    const float cy = (static_cast<float>(s_ctrl_sens_y) / 100.0f) * (s_ctrl_invert_y ? -1.0f : 1.0f);
    constexpr float kPadRadPerTick = 0.048f;  // ~165 deg/s at 100% sensitivity (60 Hz)
    // Rightward input decreases orbit yaw, matching positive mouse X.
    s_modern_yaw_delta -= rx_norm * kPadRadPerTick * cx;
    s_modern_pitch_delta -= ry_norm * kPadRadPerTick * cy;
}

void ProcessPad(int port, input::Pad& pad) {
    input::MovieControls live;
    TranslatePad(port, pad, live, false);
}

// Movie action bits follow bindings::Action. Keep their order stable on disk.
enum MovieFlag : uint32_t {
    Captured = 1, Confirm = 2, Cancel = 4, LegacyMenu = 8, MouseTail = 16,
    MenuX = 32, MenuY = 64, MenuLB = 128, MenuRB = 256,
    MenuUp = 512, MenuDown = 1024, MenuLeft = 2048, MenuRight = 4096,
    PressStart = 8192,
};

static void TranslatePad(int port, input::Pad& pad, input::MovieControls& controls, bool replay) {
    if (port != 0) return;
    controller_bindings::RecordRawPad(port, pad);
    s_player_control.store(s_player_dispatched);
    s_player_dispatched = false;
    if (!s_tutorial_drawn && s_tutorial_cells.load(std::memory_order_relaxed))
        s_tutorial_cells.store(0, std::memory_order_relaxed);
    s_tutorial_drawn = false;
    s_in_dialog.store(s_dialog_dispatched);
    s_dialog_dispatched = false;
    s_in_press_start.store(s_press_start_dispatched);
    s_press_start_dispatched = false;
    if (!replay) UpdateCaptureState();

    using namespace bindings;
    // Older input movies can mark frames with gameplay input suppressed.
    const bool suppressed = replay && (controls.flags & LegacyMenu) != 0;
    const bool gameplay = !InMenuContext();
    static bool s_prev_gameplay = false;
    if (!replay && !s_prev_gameplay && gameplay) {
        float drop_x = 0.0f, drop_y = 0.0f;
        input::ConsumeMouseDelta(drop_x, drop_y);
    }
    s_prev_gameplay = gameplay;
    if (!suppressed && !gameplay && native_menus::IsCapturingInput()) {
        pad.buttons = 0;
        for (int i = 0; i < 8; ++i) pad.analog[i] = 0;
    }
    // Remap the physical sample only, before adding desktop or guest commands.
    s_physical_sample = gameplay && !suppressed ? pad : input::Pad{};
    controller_bindings::Process(pad, s_modern_scheme, gameplay && !suppressed);
    static_assert(Count <= 32);
    State keys{};
    if (replay) {
        for (int i = 0; i < Count; ++i) keys[i] = controls.actions & (1u << i);
    } else {
        const State read_keys = Read(s_modern_scheme, gameplay);
        if (gameplay) {
            keys = read_keys;
        } else {
            // In menus, drain gameplay bindings without letting them drive desktop pad
            // (e.g. Escape->Start, Shift->B, I->Back); keep only wheel for scrolling.
            keys[CycleUp] = read_keys[CycleUp];
            keys[CycleDown] = read_keys[CycleDown];
        }
        for (int i = 0; i < Count; ++i)
            if (keys[i]) controls.actions |= 1u << i;
    }
    input::Pad desktop{.connected = true};
    for (int i = 0; i < 4; ++i)
        if (keys[Up + i]) desktop.buttons |= 1u << i;
    if (keys[Pause]) desktop.buttons |= 0x10;
    if (keys[Inventory]) desktop.buttons |= 0x20;
    if (keys[Jump]) desktop.analog[0] = 255;
    if (keys[Dash]) desktop.analog[1] = 255;
    if (!s_modern_scheme && keys[Shoot]) desktop.analog[2] = 255;
    if (keys[Sword]) desktop.analog[3] = 255;
    if (keys[Power]) desktop.analog[5] = 255;
    if (keys[Aim]) desktop.analog[6] = 255;
    if (!s_modern_scheme && keys[Lock]) desktop.analog[7] = 255;
    const int x = keys[Right] - keys[Left], y = keys[Forward] - keys[Backward];
    const int magnitude = x && y ? 23170 : 32767;
    desktop.lx = x * magnitude;
    desktop.ly = y * magnitude;
    if (desktop.buttons || desktop.lx || desktop.ly ||
        std::any_of(std::begin(desktop.analog), std::end(desktop.analog), [](auto v){ return v != 0; }))
        pad = desktop;

    const bool mouseFire = s_modern_scheme && keys[Shoot];
    const bool e_interact = keys[Interact];
    s_route_interaction = ModernGameplay() && !suppressed;
    const bool interact = e_interact || pad.analog[2] > 24;
    s_interact_pressed = s_route_interaction && interact && !s_interact_down;
    s_interact_down = interact;
    if (s_route_interaction) {
        // Consume physical RT before the lock and aim paths generate guest RT.
        pad.analog[2] = pad.analog[7] > 24 ? 255 : 0;
        pad.analog[7] = 0;
    }
    if (mouseFire) pad.analog[2] = 255;

    // Preserve 100% original Xbox controller behavior when a physical pad is actively used.
    // A lower custom threshold must also activate the Modern orbit below
    // the usual controller/mouse arbitration threshold.
    const int rightZone = controller_bindings::Deadzone(true);
    const int rightThreshold = gameplay && rightZone >= 0
        ? std::clamp(rightZone * 32767 / 100, 1, 7500) : 7500;
    const bool pad_active = pad.connected && (
        pad.buttons != 0 ||
        std::any_of(std::begin(pad.analog), std::end(pad.analog), [](uint8_t v) { return v > 24; }) ||
        std::abs(int(pad.lx)) > 7500 || std::abs(int(pad.ly)) > 7500 ||
        std::abs(int(pad.rx)) > rightThreshold || std::abs(int(pad.ry)) > rightThreshold);

    if (!replay && input::ConsumeMouseDelta(controls.dx, controls.dy)) controls.flags |= Captured;
    const bool mouse_captured = controls.flags & Captured;
    const float dx = controls.dx, dy = controls.dy;
    const int wheel = keys[CycleUp] - keys[CycleDown];
    const bool tab_target = keys[Cycle];
    const bool tab_pressed = tab_target && !s_prev_target_tab;
    s_prev_target_tab = tab_target;
    const bool cycling_locked_target = IsModernLockOnActive();
    const bool q_lock = s_modern_scheme && keys[Lock];
    const bool rb_lock = pad.analog[4] > 24;
    const bool c_recenter = s_modern_scheme && keys[Recenter];
    const bool press_start = !suppressed && !gameplay && s_in_press_start.load();
    if (!replay && !gameplay && !native_menus::IsCapturingInput()) {
        if (press_start &&
            (AnyConventionalKeyHeld() || (!mouse_captured && input::ControlActive(-SDL_BUTTON_LEFT)))) {
            controls.flags |= PressStart;
        }
        if (input::ControlActive(SDL_SCANCODE_RETURN) ||
            input::ControlActive(SDL_SCANCODE_SPACE) ||
            (!mouse_captured && input::ControlActive(-SDL_BUTTON_LEFT)))
            controls.flags |= Confirm;
        if (input::ControlActive(SDL_SCANCODE_ESCAPE) ||
            input::ControlActive(SDL_SCANCODE_BACKSPACE) ||
            (!mouse_captured && input::ControlActive(-SDL_BUTTON_RIGHT)))
            controls.flags |= Cancel;
        if (input::ControlActive(SDL_SCANCODE_E, false)) controls.flags |= MenuX;
        if (input::ControlActive(SDL_SCANCODE_F, false)) controls.flags |= MenuY;
        if (input::ControlActive(SDL_SCANCODE_Q, false)) controls.flags |= MenuLB;
        if (input::ControlActive(SDL_SCANCODE_R, false)) controls.flags |= MenuRB;
        if (input::ControlActive(SDL_SCANCODE_W, false) ||
            input::ControlActive(SDL_SCANCODE_UP, false) || wheel > 0) controls.flags |= MenuUp;
        if (input::ControlActive(SDL_SCANCODE_S, false) ||
            input::ControlActive(SDL_SCANCODE_DOWN, false) || wheel < 0) controls.flags |= MenuDown;
        if (input::ControlActive(SDL_SCANCODE_A, false) ||
            input::ControlActive(SDL_SCANCODE_LEFT, false)) controls.flags |= MenuLeft;
        if (input::ControlActive(SDL_SCANCODE_D, false) ||
            input::ControlActive(SDL_SCANCODE_RIGHT, false)) controls.flags |= MenuRight;
    }
    const bool enter_confirm = controls.flags & Confirm;
    const bool back_cancel = controls.flags & Cancel;
    const bool press_start_flag = (controls.flags & PressStart) != 0;
    const bool menu_extra = !gameplay && ((controls.flags & (MenuX | MenuY | MenuLB | MenuRB | MenuUp | MenuDown | MenuLeft | MenuRight)) != 0);

    const bool classic_cycle_input = gameplay && !cycling_locked_target && (tab_target || wheel != 0.0f);
    const bool any_kbm_extra = controls.actions != 0 || q_lock || keys[Sword] || keys[Dash] || e_interact || c_recenter ||
                               enter_confirm || back_cancel || press_start_flag || menu_extra || classic_cycle_input ||
                               (!gameplay && (dx != 0.0f || dy != 0.0f)) ||
                               (mouse_captured && (dx != 0.0f || dy != 0.0f));

    bool swallow_now = false;
    if (s_swallow_until_release) {
        const bool held = (!replay && !gameplay &&
                           (AnyConventionalKeyHeld() ||
                            (!mouse_captured &&
                             (input::ControlActive(-SDL_BUTTON_LEFT, false) ||
                              input::ControlActive(-SDL_BUTTON_RIGHT, false))))) ||
                          press_start_flag || enter_confirm || back_cancel || menu_extra ||
                          controls.actions != 0 || ((pad.buttons & 0x10u) != 0u) ||
                          pad.analog[0] > 24;
        if (held && !gameplay && !suppressed) {
            swallow_now = true;
        } else {
            s_swallow_until_release = false;
        }
    }

    if (pad_active && !any_kbm_extra) {
        s_controller_override = true;
        s_mouse_active = false;
        s_mouse_rx = 0.0f;
        s_mouse_ry = 0.0f;
        if (swallow_now) {
            pad.buttons &= ~0x001Fu;
            pad.analog[0] = 0;
            pad.analog[1] = 0;
        } else if (press_start && (((pad.buttons & 0x10u) != 0u) || pad.analog[0] > 24)) {
            pad.buttons |= 0x0010u;
        }
    } else {
        if (any_kbm_extra || !pad.connected) {
            s_controller_override = false;
        }
        if (!s_controller_override) {
            pad.connected = true;
            if (swallow_now) {
                pad.buttons = 0;
                std::fill(std::begin(pad.analog), std::end(pad.analog), 0);
            } else if (press_start) {
                if (press_start_flag || enter_confirm || back_cancel || menu_extra || controls.actions != 0) {
                    pad.buttons = 0x0010u;
                }
            } else {
                if (e_interact && !s_route_interaction) pad.analog[0] = 255;
                if (enter_confirm) pad.analog[0] = 255; // A: Menu confirm
                if (back_cancel) pad.analog[1] = 255;   // B: Menu cancel
                if (!gameplay) {
                    if (controls.flags & MenuX) pad.analog[2] = 255;   // X: Secondary
                    if (controls.flags & MenuY) pad.analog[3] = 255;   // Y: Additional
                    if (controls.flags & MenuLB) pad.analog[5] = 255;  // White / LB
                    if (controls.flags & MenuRB) pad.analog[4] = 255;  // Black / RB
                    if (controls.flags & MenuUp) pad.buttons |= 0x0001u;
                    if (controls.flags & MenuDown) pad.buttons |= 0x0002u;
                    if (controls.flags & MenuLeft) pad.buttons |= 0x0004u;
                    if (controls.flags & MenuRight) pad.buttons |= 0x0008u;
                }
            }

            // Target cycling via Mouse Wheel or Tab (pulses Black and, when locked on, R-stick X).
            if (classic_cycle_input) {
                s_wheel_pulse_dir = (wheel > 0.0f) ? -1 : 1;
                pad.analog[4] = 255;  // Black
                if (pad.analog[7] > 0) {
                    pad.rx = static_cast<int16_t>(s_wheel_pulse_dir * 32767);
                }
            }
        }
    }

    if (ModernGameplay()) {
        if (ModernManualAim(pad.analog[6], q_lock || rb_lock)) {
            pad.analog[7] = 255;
            pad.analog[4] = 0;
        }
    } else {
        if (q_lock && pad.analog[6] > 24) pad.analog[7] = 255;
        s_manual_aim = pad.analog[6] > 24 && pad.analog[7] > 24;
    }

    // Track R3 edge for Modern manual recenter.
    const bool r3_down = (pad.buttons & 0x0080u) != 0u;
    const bool r3_pressed = r3_down && !s_prev_r3;
    s_prev_r3 = r3_down;

    if (IsModernCameraActive()) {
        // Free 360-degree camera mode: feed mouse or controller right stick into Modern camera,
        // and prevent the guest's coupled camera from also rotating/re-centering from rx/ry.
        if (c_recenter || r3_pressed) {
            s_modern_recenter = true;
        }
        if (mouse_captured && (dx != 0.0f || dy != 0.0f)) {
            const float sx = (static_cast<float>(s_sens_x) / 100.0f) * (s_invert_x ? -1.0f : 1.0f);
            const float sy = (static_cast<float>(s_sens_y) / 100.0f) * (s_invert_y ? -1.0f : 1.0f);
            constexpr float kModernSensScale = 0.33f;
            constexpr float kMouseRadPerPixel = 0.0032f * kModernSensScale;
            s_modern_yaw_delta -= dx * kMouseRadPerPixel * sx;
            s_modern_pitch_delta += dy * kMouseRadPerPixel * sy;
        } else if (s_controller_override) {
            AccumulateModernStick(pad.rx, pad.ry);
        }

        StepModernLockOnToggle(q_lock || rb_lock, false);
        if (rb_lock) {
            pad.analog[4] = 0;
        }
        pad.analog[7] = s_modern_lockon_toggled ? 255 : 0;
        // The guest handles next-target on the native L3 press edge.
        // Its selector has no reverse direction, so both wheel senses ask
        // for the next enemy through the same native mechanism.
        if (cycling_locked_target && s_modern_lockon_toggled && (tab_pressed || wheel != 0.0f)) {
            pad.buttons |= 0x0040u;
        }

        s_mouse_active = false;
        s_mouse_rx = 0.0f;
        s_mouse_ry = 0.0f;
        pad.rx = 0;
        pad.ry = 0;
        return;
    }

    if (!ModernGameplay()) ResetModernLockOn();

    if (s_controller_override) {
        return;
    }

    // Relative mouse for Classic and Modern manual aim.
    const auto now = Clock::now();
    if (mouse_captured && (dx != 0.0f || dy != 0.0f)) {
        const float sx = (static_cast<float>(s_sens_x) / 100.0f) * (s_invert_x ? -1.0f : 1.0f);
        const float sy = (static_cast<float>(s_sens_y) / 100.0f) * (s_invert_y ? -1.0f : 1.0f);
        constexpr float kBaseMouseScale = 0.045f;
        s_mouse_rx = std::clamp(dx * kBaseMouseScale * sx, -1.0f, 1.0f);
        s_mouse_ry = std::clamp(-dy * kBaseMouseScale * sy, -1.0f, 1.0f);
        s_last_mouse_move = now;
        s_mouse_active = true;

        pad.rx = static_cast<int16_t>(s_mouse_rx * 32767.0f);
        pad.ry = static_cast<int16_t>(s_mouse_ry * 32767.0f);
    } else if (mouse_captured && s_mouse_active) {
        const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - s_last_mouse_move).count();
        // Preserve the Classic mouse tail even when replay timing differs.
        if (!replay && !ModernGameplay() && elapsed_ms < 220) controls.flags |= MouseTail;
        if (controls.flags & MouseTail) {
            s_mouse_rx = 0.0001f;
            s_mouse_ry = 0.0f;
        } else {
            s_mouse_active = false;
            s_mouse_rx = 0.0f;
            s_mouse_ry = 0.0f;
        }
    } else {
        s_mouse_active = false;
        s_mouse_rx = 0.0f;
        s_mouse_ry = 0.0f;
    }
}

}  // namespace kbm_input

// The guest normally tries interaction on X before falling through to
// shooting. Give only the interaction query the X/E edge. Restore the
// actual fire input for the rest of the dispatcher, even on a miss.
X86_FUNC(sub_000EEC00) {
    using namespace kbm_input;
    if (!s_route_interaction || !ModernGameplay()) {
        __imp__sub_000EEC00(ctx, base);
        return;
    }
    const uint32_t edges = ctx.eax + 0x704u;
    const uint32_t saved = kernel::R32(edges);
    constexpr uint32_t x = 0x0400u;
    kernel::W32(edges, (saved & ~x) | (s_interact_pressed ? x : 0u));
    s_interact_pressed = false;
    __imp__sub_000EEC00(ctx, base);
    kernel::W32(edges, saved);
}

// Track guest gameplay / pause state cleanly for mouse capture & menu release.
X86_FUNC(sub_000125A0) {
    const uint32_t appAddr = kernel::R32(ctx.esp + 0x4u);
    __imp__sub_000125A0(ctx, base);
    if (appAddr != 0u) {
        kbm_input::s_in_gameplay = (kernel::R32(0x005C1790u) != 0u);
        const bool now_paused = (kernel::R32(appAddr + 0xCu) != 0u);
        const bool was_paused = kbm_input::s_paused.exchange(now_paused);
        if (was_paused && !now_paused) {
            // Discard any queued mouse delta from paused/unpaused cursor transition.
            float drop_x = 0.0f, drop_y = 0.0f;
            input::ConsumeMouseDelta(drop_x, drop_y);
        }
    }
}

// Only the tutorial window (sub_0011CF00) shares its inline X glyph
// with the separate advance sprite. Keep that sprite on the menu binding.
// The text builder consumes the glyph codes synchronously, before Vulkan
// resolves the atlas on the render thread.
X86_EXTERN_FUNC(__imp__sub_000480D0);
X86_FUNC(sub_000480D0) {
    using namespace kbm_input;
    if (kernel::R32(ctx.esp) != 0x0011CF3Fu || !s_in_gameplay || s_paused || !InMenuContext()) {
        __imp__sub_000480D0(ctx, base);
        return;
    }

    const uint32_t lesson = kernel::R32(ctx.edi + 0x158);
    const auto language = static_cast<tutorial_text::Language>(kernel::R32(0x005CB0D0));
    const tutorial_text::Controls controls{language, IsModernScheme(), UsingController()};
    const uint32_t group = kernel::R32(lesson + 0x18);
    const uint32_t page = kernel::R32(lesson + 0x20);
    const auto line = tutorial_text::encode(controls.line(group, page));

    // The guest measures and queues the text synchronously. Reserve space
    // above a copy of the return address and six arguments (ret 0x18).
    constexpr uint32_t scratch = 256, args = 7 * sizeof(uint32_t);
    const bool adapted = !line.empty() && line.size() + 1 <= scratch - args;
    if (adapted) {
        ctx.esp -= scratch;
        std::memcpy(base + ctx.esp, base + ctx.esp + scratch, args);
        std::memcpy(base + ctx.esp + args, line.c_str(), line.size() + 1);
        kernel::W32(ctx.esp + 8, ctx.esp + args);
    }
    const uint32_t text = kernel::R32(ctx.esp + 8);
    uint32_t cells = 0;
    uint8_t* shoot = nullptr;
    if (text) {
        for (auto* p = base + text; *p; ++p) {
            if (*p != 0xF0 || p[1] < 0x40 || p[1] > 0x45) continue;
            ++p;
            cells |= 1u << (*p - 0x40);
            if (*p == 0x42) shoot = p;
        }
    }
    // The shooting lesson has one X and no White. Borrow White only
    // while laying out that line, then restore the localized source.
    if (cells & (1u << 4)) {
        shoot = nullptr;
        cells &= ~(1u << 2);
    }
    if (shoot) *shoot = 0x44;
    s_tutorial_drawn = true;
    s_tutorial_cells.store(cells, std::memory_order_relaxed);
    __imp__sub_000480D0(ctx, base);
    if (shoot) *shoot = 0x42;
    if (adapted) ctx.esp += scratch;
}

X86_FUNC(sub_0028F020) {
    const uint32_t retAddr = kernel::R32(ctx.esp);
    __imp__sub_0028F020(ctx, base);
    if (retAddr == 0x00252539u) {
        kbm_input::s_dialog_dispatched = true;
    } else if (retAddr == 0x000411FCu) {
        kbm_input::s_press_start_dispatched = true;
        if ((ctx.eax & 0x10u) != 0u) {
            kbm_input::s_swallow_until_release = true;
        }
    }
}

// Apply custom native thresholds before the existing mouse and replay overrides.
X86_FUNC(sub_0028FB50) {
    const uint32_t padObj = ctx.ecx;
    __imp__sub_0028FB50(ctx, base);
    if (padObj && kbm_input::s_physical_sample.connected) {
        kbm_input::OverrideNativeStick(padObj, false);
        if (!kbm_input::ModernGameplay() && !kbm_input::s_mouse_active)
            kbm_input::OverrideNativeStick(padObj, true);
    }
    // Replay feeds the guest directly, bypassing ProcessPad. Allow a replay
    // with authored raw right-stick samples to exercise the Modern orbit.
    static const bool replayOrbit = std::getenv("XBE_INPUT_REPLAY") &&
                                    std::getenv("CRIMSON_SEA_REPLAY_CAMERA");
    if (padObj != 0u && replayOrbit && !input::ReplayingSource() && kbm_input::ModernGameplay()) {
        // FC60 builds held/pressed masks from these raw analog bytes after FB50.
        const uint16_t shoulders = kernel::R16(padObj + 0x0Au);
        const uint16_t triggers = kernel::R16(padObj + 0x0Cu);
        const bool toggleDown = (shoulders & 0xFFu) > 24u || (triggers >> 8) > 24u;
        kernel::W16(padObj + 0x0Au, shoulders & 0xFF00u);
        if (kbm_input::ModernManualAim(triggers & 0xFFu, toggleDown)) {
            kernel::W16(padObj + 0x0Cu, triggers | 0xFF00u);
            return; // Leave the right stick available to the aim handler.
        }
        kbm_input::StepModernLockOnToggle(toggleDown, false);
        kernel::W16(padObj + 0x0Cu, (triggers & 0xFFu) |
                    (kbm_input::s_modern_lockon_toggled ? 0xFF00u : 0u));
        const uint32_t axes = kernel::R32(padObj + 0x12u);
        kbm_input::AccumulateModernStick(static_cast<int16_t>(axes),
                                         static_cast<int16_t>(axes >> 16));
        kernel::W32(padObj + 0x24u, 0u);
        kernel::W32(padObj + 0x28u, 0u);
        return;
    }
    if (padObj != 0u && !kbm_input::s_controller_override && kbm_input::s_mouse_active) {
        kernel::W32(padObj + 0x24u, std::bit_cast<uint32_t>(kbm_input::s_mouse_rx));
        kernel::W32(padObj + 0x28u, std::bit_cast<uint32_t>(kbm_input::s_mouse_ry));
    }
}

// Only the native aiming routine reads the redirected axes. Leave movement,
// camera and menu consumers on their original stick layout.
X86_FUNC(sub_000F7DF0) {
    using namespace kbm_input;
    if (!ModernGameplay() || !s_manual_aim) {
        __imp__sub_000F7DF0(ctx, base);
        return;
    }
    const uint32_t stick = kernel::R32(ctx.ecx + 0x70Cu);
    // 28EF80 returns pad + 0x1C. Raw RX/RY are at pad + 0x12/0x14.
    const uint32_t axes = kernel::R32(stick - 0x0Au);
    const bool mouse = s_mouse_active && !s_controller_override;
    const float x = mouse ? s_mouse_rx :
        ControllerAxis(static_cast<int16_t>(axes), s_ctrl_sens_x, s_ctrl_invert_x);
    const float y = mouse ? s_mouse_ry :
        ControllerAxis(static_cast<int16_t>(axes >> 16), s_ctrl_sens_y, s_ctrl_invert_y);
    // F7DF0 subtracts 0.30 then divides by 0.70. Both sources have
    // already been filtered, so encode their full range above that threshold.
    const auto encode = [](float value) {
        const float axis = value == 0.0f ? 0.0f :
            std::copysign(0.30f + 0.70f * std::min(std::fabs(value), 1.0f), value);
        return std::bit_cast<uint32_t>(axis);
    };
    const uint32_t lx = kernel::R32(stick);
    const uint32_t ly = kernel::R32(stick + 4u);
    kernel::W32(stick, encode(x));
    kernel::W32(stick + 4u, encode(y));
    __imp__sub_000F7DF0(ctx, base);
    kernel::W32(stick, lx);
    kernel::W32(stick + 4u, ly);
}
