#include "game/controller_bindings.h"
#include "app/app.h"
#include "core/input.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <string_view>
#include <toml++/toml.hpp>

namespace controller_bindings {
namespace {
// Slots follow PollLive: eight digital bits followed by eight analog bytes.
// Each row describes the existing action before the Modern input translation.
struct Slot {
    const char* button;
    const char* classic;
    const char* modern;
};
constexpr Slot slots[] = {
    {"Up", "D-pad up", "D-pad up"},
    {"Down", "D-pad down", "D-pad down"},
    {"Left", "D-pad left", "D-pad left"},
    {"Right", "D-pad right", "D-pad right"},
    {"Start", "Pause", "Pause"},
    {"Back", "Inventory", "Inventory"},
    {"L3", "Cycle target", "Cycle target"},
    {"R3", "Right stick click", "Recenter"},
    {"A", "Jump / Interact", "Jump"},
    {"B", "Dash / Turn", "Dash / Turn"},
    {"X", "Shoot", "Interact"},
    {"Y", "Sword", "Sword"},
    {"RB", "Black / Cycle target", "Lock-on"},
    {"LB", "Neo-Psionic", "Neo-Psionic"},
    {"LT", "Strafe / Aim", "Manual aim"},
    {"RT", "Lock-on", "Shoot"},
};
constexpr int count = std::size(slots);
using Profile = std::array<int, count>;
constexpr Profile Defaults() {
    Profile p{};
    for (int i = 0; i < count; ++i) p[i] = i;
    return p;
}
constexpr const char* sections[] = {"controller_classic", "controller_modern"};
Profile profiles[] = {Defaults(), Defaults()};
std::mutex guard;
constexpr const char* zoneKeys[] = {"left_stick_deadzone", "right_stick_deadzone"};
std::atomic<int> zones[] = {-1, -1};
std::atomic<bool> vibration{true};
std::mutex raw_pad_guard;
input::Pad raw_pad0{};

Profile Snapshot(bool modern) {
    std::lock_guard lock(guard);
    return profiles[modern];
}

uint8_t Value(const input::Pad& pad, int index) {
    if (index < 8) return (pad.buttons & (1u << index)) ? 255 : 0;
    return pad.analog[index - 8];
}
} // namespace

std::string_view PhysicalButton(std::string_view button, bool modern) {
    const auto profile = Snapshot(modern);
    for (int i = 0; i < count; ++i)
        if (button == slots[i].button) return slots[profile[i]].button;
    return {};
}

int Deadzone(bool right) {
    return zones[right].load(std::memory_order_relaxed);
}

void Rumble(int, uint16_t& left, uint16_t& right) {
    if (!vibration.load()) left = right = 0;
}

void Process(input::Pad& pad, bool modern, bool gameplay) {
    if (!gameplay || !pad.connected) return;
    const Profile profile = Snapshot(modern);
    if (profile == Defaults()) return;

    // Always read from the original sample, including when swapping two buttons.
    const input::Pad physical = pad;
    pad.buttons &= 0xff00;
    for (int i = 0; i < count; ++i) {
        const uint8_t value = Value(physical, profile[i]);
        if (i < 8) {
            if (value > 24) pad.buttons |= 1u << i;
        } else if (i < 14) {
            pad.analog[i - 8] = value > 24 ? 255 : 0;
        } else {
            pad.analog[i - 8] = value;
        }
    }
}

void Load(const void* settings) {
    const auto* table = static_cast<const toml::table*>(settings);
    for (int i = 0; i < 2; ++i) {
        const int value = table ? (*table)[zoneKeys[i]].value<int>().value_or(-1) : -1;
        zones[i] = value >= -1 && value <= 95 ? value : -1;
    }
    vibration = !table || (*table)["controller_vibration"].value_or(true);
    std::lock_guard lock(guard);
    for (int m = 0; m < 2; ++m) {
        profiles[m] = Defaults();
        if (!settings) continue;
        const auto section = (*static_cast<const toml::table*>(settings))[sections[m]];
        if (!section.is_table()) continue;
        Profile p = Defaults();
        std::array<bool, count> used{};
        bool valid = true;
        for (int i = 0; i < count; ++i) {
            const auto entry = section[slots[i].button];
            if (entry) {
                const auto name = entry.value_exact<std::string_view>();
                const auto it = std::find_if(std::begin(slots), std::end(slots),
                    [&](const Slot& s) { return name && *name == s.button; });
                if (it == std::end(slots)) { valid = false; break; }
                p[i] = int(it - std::begin(slots));
            }
            if (used[p[i]]) { valid = false; break; }
            used[p[i]] = true;
        }
        if (valid) profiles[m] = p;
    }
}

void Save(void* settings) {
    auto& table = *static_cast<toml::table*>(settings);
    for (int i = 0; i < 2; ++i) table.insert_or_assign(zoneKeys[i], zones[i].load());
    table.insert_or_assign("controller_vibration", vibration.load());
    for (int m = 0; m < 2; ++m) {
        const auto p = Snapshot(m);
        toml::table section;
        for (int i = 0; i < count; ++i)
            section.insert_or_assign(slots[i].button, slots[p[i]].button);
        table.insert_or_assign(sections[m], std::move(section));
    }
}

int SlotCount() { return count; }

int DisplaySlotOrder(int display_idx) {
    static constexpr int kOrder[count] = {8, 9, 10, 11, 12, 13, 14, 15, 6, 7, 4, 5, 0, 1, 2, 3};
    if (display_idx < 0 || display_idx >= count) return 0;
    return kOrder[display_idx];
}

const char* ActionLabel(int slot_idx, bool modern) {
    if (slot_idx < 0 || slot_idx >= count) return "";
    return modern ? slots[slot_idx].modern : slots[slot_idx].classic;
}

const char* ButtonName(int btn_idx) {
    if (btn_idx < 0 || btn_idx >= count) return "";
    return slots[btn_idx].button;
}

int Binding(int slot_idx, bool modern) {
    if (slot_idx < 0 || slot_idx >= count) return 0;
    return Snapshot(modern)[slot_idx];
}

int FindOwner(int physical_btn, bool modern) {
    const auto p = Snapshot(modern);
    for (int i = 0; i < count; ++i) {
        if (p[i] == physical_btn) return i;
    }
    return -1;
}

void Swap(int slot_a, int slot_b, bool modern) {
    if (slot_a < 0 || slot_a >= count || slot_b < 0 || slot_b >= count || slot_a == slot_b) return;
    {
        std::lock_guard lock(guard);
        std::swap(profiles[modern][slot_a], profiles[modern][slot_b]);
    }
    app::Save();
}

void SetDeadzone(bool right, int value) {
    zones[right] = std::clamp(value, -1, 95);
    app::Save();
}

bool Vibration() {
    return vibration.load(std::memory_order_relaxed);
}

void SetVibration(bool enabled) {
    vibration = enabled;
    if (!enabled) {
        for (int port = 0; port < 4; ++port) input::Rumble(port, 0, 0);
    }
    app::Save();
}

void ResetProfileDefaults(bool modern) {
    {
        std::lock_guard lock(guard);
        profiles[modern] = Defaults();
    }
    app::Save();
}

void RecordRawPad(int port, const input::Pad& pad) {
    if (port != 0) return;
    std::lock_guard lock(raw_pad_guard);
    raw_pad0 = pad;
}

int PollPhysicalButton() {
    input::Pad pad;
    {
        std::lock_guard lock(raw_pad_guard);
        pad = raw_pad0;
    }
    if (!pad.connected) return -1;
    for (int i = 0; i < count; ++i) {
        if (Value(pad, i) > 64) return i;
    }
    return -1;
}

} // namespace controller_bindings
