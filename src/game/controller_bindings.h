#pragma once
#include <cstdint>
#include <string_view>

namespace input { struct Pad; }

namespace controller_bindings {
std::string_view PhysicalButton(std::string_view button, bool modern);
int Deadzone(bool right);
void Rumble(int port, uint16_t& left, uint16_t& right);
void Load(const void* settings);
void Save(void* settings);
void Process(input::Pad& pad, bool modern, bool gameplay);

int SlotCount();
int DisplaySlotOrder(int display_idx);
const char* ActionLabel(int slot_idx, bool modern);
const char* ButtonName(int btn_idx);
int Binding(int slot_idx, bool modern);
int FindOwner(int physical_btn, bool modern);
void Swap(int slot_a, int slot_b, bool modern);
void SetDeadzone(bool right, int value);
bool Vibration();
void SetVibration(bool enabled);
void ResetProfileDefaults(bool modern);
void RecordRawPad(int port, const input::Pad& pad);
int PollPhysicalButton();
}
