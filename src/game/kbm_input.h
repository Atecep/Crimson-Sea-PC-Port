#pragma once

#include <cstdint>

namespace input {
struct Pad;
}

namespace kbm_input {

void LoadSettings(const void* toml_table);
void SaveSettings(void* toml_table);
void Init();
void ProcessPad(int port, input::Pad& pad);

uint32_t& MouseSensitivityX();
uint32_t& MouseSensitivityY();
bool& MouseInvertX();
bool& MouseInvertY();

uint32_t& CtrlSensitivityX();
uint32_t& CtrlSensitivityY();
bool& CtrlInvertX();
bool& CtrlInvertY();

bool IsModernScheme();
void SetModernScheme(bool modern);

bool UsingController();
bool InMenuContext();
uint32_t TutorialCells();
void NotePlayerDispatch();
bool InMessageContext();

bool IsModernCameraActive();
bool IsModernManualAimActive();
void ConsumeModernCameraInput(float& yawDelta, float& pitchDelta, bool& recenter);
bool IsModernLockOnActive();
uint32_t ModernLockOnTarget();
bool IsModernLockOnPending();
void UpdateModernLockOnTarget(uint32_t target, bool attempted);
void AcceptModernLockOnCycle(uint32_t before, uint32_t after);
bool IsModernLockOnCameraFollow();
void SetModernLockOnCameraFollow(bool follow);
void ResetDefaults();

}  // namespace kbm_input
