#include "game/key_bindings.h"
#include "app/app.h"
#include "core/desktop_input.h"
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <mutex>
#include <toml++/toml.hpp>

namespace bindings {
namespace {
constexpr int wheelUp = -6, wheelDown = -7;
using Pair = std::array<int, 2>;
using Profile = std::array<Pair, Count>;
struct Entry { const char* id; const char* label; Pair keys; };
constexpr Entry actions[] = {
    {"forward", "Forward", {SDL_SCANCODE_W}},
    {"backward", "Backward", {SDL_SCANCODE_S}},
    {"left", "Left", {SDL_SCANCODE_A}},
    {"right", "Right", {SDL_SCANCODE_D}},
    {"jump", "Jump", {SDL_SCANCODE_SPACE}},
    {"dash", "Dash / Turn", {SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT}},
    {"shoot", "Shoot", {-SDL_BUTTON_LEFT}},
    {"sword", "Sword", {-SDL_BUTTON_MIDDLE, SDL_SCANCODE_V}},
    {"power", "Neo-Psionic", {SDL_SCANCODE_F}},
    {"aim", "Strafe / Aim", {-SDL_BUTTON_RIGHT}},
    {"lock", "Lock-on", {SDL_SCANCODE_Q}},
    {"interact", "Interact", {SDL_SCANCODE_E}},
    {"cycle", "Cycle target", {SDL_SCANCODE_TAB}},
    {"cycle_up", "Cycle target (+)", {wheelUp}},
    {"cycle_down", "Cycle target (-)", {wheelDown}},
    {"inventory", "Inventory", {SDL_SCANCODE_I}},
    {"pause", "Pause", {SDL_SCANCODE_ESCAPE}},
    {"up", "D-pad up", {SDL_SCANCODE_UP}},
    {"down", "D-pad down", {SDL_SCANCODE_DOWN}},
    {"dleft", "D-pad left", {SDL_SCANCODE_LEFT}},
    {"dright", "D-pad right", {SDL_SCANCODE_RIGHT}},
    {"recenter", "Recenter", {SDL_SCANCODE_C}},
};
static_assert(std::size(actions) == Count);
constexpr int Size(bool modern) { return modern ? Count : Recenter; }
constexpr Profile Defaults(bool modern) {
    Profile result{};
    for (int i = 0; i < Size(modern); ++i) result[i] = actions[i].keys;
    return result;
}
constexpr const char* sections[] = {"keyboard_classic", "keyboard_modern"};
Profile profiles[] = {Defaults(false), Defaults(true)};
std::mutex guard;

bool Valid(int key) {
    return (key >= wheelDown && key <= 0) ||
        (key < SDL_SCANCODE_COUNT && key > 0 &&
         SDL_GetScancodeName(static_cast<SDL_Scancode>(key))[0]);
}

int Conflict(const Profile& profile, int key, int action, int slot) {
    if (key) for (int i = 0; i < Count; ++i)
        for (int j = 0; j < 2; ++j)
            if ((i != action || j != slot) && profile[i][j] == key) return i;
    return -1;
}

Profile Snapshot(bool modern) {
    std::lock_guard lock(guard);
    return profiles[modern];
}
} // namespace

void Load(const void* settings) {
    std::lock_guard lock(guard);
    for (int m = 0; m < 2; ++m) {
        Profile p = Defaults(m);
        profiles[m] = p;
        if (!settings) continue;
        const auto section = (*static_cast<const toml::table*>(settings))[sections[m]];
        bool valid = true;
        for (int i = 0; i < Size(m); ++i) {
            const auto row = section[actions[i].id];
            if (!row) continue;
            if (!row.is_array() || row.as_array()->size() != 2) { valid = false; break; }
            for (int j = 0; j < 2; ++j) {
                p[i][j] = row[j].value<int>().value_or(SDL_SCANCODE_COUNT);
                valid &= Valid(p[i][j]);
            }
        }
        for (int i = 0; i < Size(m); ++i)
            for (int j = 0; j < 2; ++j)
                valid &= Conflict(p, p[i][j], i, j) < 0;
        if (valid) profiles[m] = p;
    }
}

void Save(void* settings) {
    auto& table = *static_cast<toml::table*>(settings);
    for (int m = 0; m < 2; ++m) {
        const auto p = Snapshot(m);
        toml::table section;
        for (int i = 0; i < Size(m); ++i)
            section.insert_or_assign(actions[i].id, toml::array{p[i][0], p[i][1]});
        table.insert_or_assign(sections[m], std::move(section));
    }
}

State Read(bool modern, bool gameplay) {
    const auto custom = Snapshot(modern);
    const auto p = gameplay ? custom : Defaults(modern);
    State state{};
    const float wheel = input::ConsumeMouseWheel();
    for (int i = 0; i < Size(modern); ++i) {
        for (int key : p[i]) {
            if (!key) continue;
            if (key == wheelUp) state[i] |= wheel > 0;
            else if (key == wheelDown) state[i] |= wheel < 0;
            else state[i] |= input::ControlActive(key, i > Right);
        }
    }
    // A tap in a menu must not survive as a pending gameplay press (or vice versa).
    const auto inactive = gameplay ? Defaults(modern) : custom;
    for (int i = 0; i < Size(modern); ++i)
        for (int key : inactive[i])
            if (key && key > wheelUp && (i <= Right || inactive[i] != p[i]))
                input::ControlActive(key);
    return state;
}

static const char* Name(int key) {
    constexpr const char* mouse[] = {"Unbound", "Mouse left", "Mouse middle",
        "Mouse right", "Mouse 4", "Mouse 5", "Wheel up", "Wheel down"};
    return key <= 0 ? mouse[-key] : SDL_GetScancodeName(static_cast<SDL_Scancode>(key));
}

static int Capture() {
    const float wheel = input::ConsumeMouseWheel();
    if (wheel) return wheel > 0 ? wheelUp : wheelDown;
    for (int k = -SDL_BUTTON_X2; k < SDL_SCANCODE_COUNT; ++k)
        if (k && input::ControlActive(k) && Valid(k)) return k;
    return 0;
}

int ActionCount(bool modern) {
    return Size(modern);
}

const char* ActionLabel(int action, bool modern) {
    if (action < 0 || action >= Size(modern)) return "";
    return (modern && action == Aim) ? "Manual aim" : actions[action].label;
}

int Binding(int action, int slot, bool modern) {
    if (action < 0 || action >= Size(modern) || slot < 0 || slot > 1) return 0;
    return Snapshot(modern)[action][slot];
}

const char* KeyName(int key) {
    if (!Valid(key)) return "Unbound";
    return Name(key);
}

int PollCapture() {
    return Capture();
}

int Assign(int action, int slot, int key, bool modern) {
    if (action < 0 || action >= Size(modern) || slot < 0 || slot > 1 || !Valid(key)) return -1;
    auto p = Snapshot(modern);
    const int conflict = Conflict(p, key, action, slot);
    if (conflict >= 0) return conflict;
    p[action][slot] = key;
    {
        std::lock_guard lock(guard);
        profiles[modern] = p;
    }
    app::Save();
    return -1;
}

void Clear(int action, int slot, bool modern) {
    if (action < 0 || action >= Size(modern) || slot < 0 || slot > 1) return;
    {
        std::lock_guard lock(guard);
        profiles[modern][action][slot] = 0;
    }
    app::Save();
}

void ResetProfileDefaults(bool modern) {
    {
        std::lock_guard lock(guard);
        profiles[modern] = Defaults(modern);
    }
    app::Save();
}

int PrimaryBinding(Action action, bool modern) {
    const int idx = static_cast<int>(action);
    if (idx < 0 || idx >= Count) return 0;
    const auto p = Snapshot(modern);
    return p[idx][0] ? p[idx][0] : p[idx][1];
}

std::string PrimaryLabel(Action action, bool modern) {
    const int key = PrimaryBinding(action, modern);
    if (!key) return "";
    if (key == -SDL_BUTTON_LEFT) return "Mouse Left";
    if (key == -SDL_BUTTON_RIGHT) return "Mouse Right";
    if (key == -SDL_BUTTON_MIDDLE) return "Mouse Middle";
    if (key == -SDL_BUTTON_X1) return "Mouse X1";
    if (key == -SDL_BUTTON_X2) return "Mouse X2";
    if (key == wheelUp) return "Wheel Up";
    if (key == wheelDown) return "Wheel Down";
    const char* name = SDL_GetScancodeName(static_cast<SDL_Scancode>(key));
    return name ? std::string(name) : std::string{};
}
} // namespace bindings
