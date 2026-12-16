#pragma once
#include <array>
#include <string>

namespace bindings {
enum Action {
    Forward, Backward, Left, Right, Jump, Dash, Shoot, Sword, Power, Aim, Lock,
    Interact, Cycle, CycleUp, CycleDown, Inventory, Pause, Up, Down, DLeft, DRight,
    Recenter, Count
};
using State = std::array<bool, Count>;
State Read(bool modern, bool gameplay);
int PrimaryBinding(Action action, bool modern);
std::string PrimaryLabel(Action action, bool modern);
void Load(const void* settings);
void Save(void* settings);

int ActionCount(bool modern);
const char* ActionLabel(int action, bool modern);
int Binding(int action, int slot, bool modern);
const char* KeyName(int key);
int PollCapture();
int Assign(int action, int slot, int key, bool modern);
void Clear(int action, int slot, bool modern);
void ResetProfileDefaults(bool modern);
}
