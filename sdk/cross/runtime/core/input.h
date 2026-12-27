#pragma once
#include <cstdint>

namespace input {

// the console controller's report, analog buttons are 0-255
struct Pad {
    bool connected = false;
    uint16_t buttons = 0;  // dpad up/down/left/right, start, back, left thumb, right thumb
    uint8_t analog[8] = {};  // A B X Y black white left trigger right trigger
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
    bool operator==(const Pad&) const = default;
};

// Optional version 2 movies capture the source pad before title translation.
// The title defines action bits and flags and consumes the same sample on replay.
struct MovieControls {
    uint32_t actions = 0, flags = 0;
    float dx = 0, dy = 0;
};
using MovieTranslator = void (*)(int port, Pad&, MovieControls&, bool replay);
void SetMovieTranslator(MovieTranslator translate);  // register before InitRecording
bool ReplayingSource();

bool InitRecording();  // after SDL input initialization, before boot
void AdvanceFrame();   // at the guest Swap boundary
void MarkRecording();  // window thread

void Init();  // window thread, before boot
bool AnyController();  // one is connected
void DeviceChanged(uint32_t id, bool added);  // window thread, SDL gamepad hotplug events
// the controller on that port, then GameInfo::pad
Pad Poll(int port);
bool Connected(int port);
enum class GamepadStyle : uint8_t { Unknown = 0, Xbox = 1, PlayStation = 2 };
GamepadStyle ConnectedGamepadStyle(int port = 0);
void Rumble(int port, uint16_t left, uint16_t right);

}  // namespace input
