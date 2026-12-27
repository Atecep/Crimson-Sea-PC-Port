// controllers through SDL: Xbox, PlayStation and Switch pads read into the console controller's report
#include "core/input.h"
#include "core/desktop_input.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <limits>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "app/app.h"
#include "core/log.h"

namespace input {

namespace {

// a controller takes the lowest free port when it is plugged in and keeps it until it is unplugged
std::mutex g_lock;
bool g_sdl = false;
SDL_Gamepad* g_pads[4] = {};

enum class MovieMode { Off, Record, Replay };
struct InputFrame {
    unsigned ports = 0;
    unsigned sampled = 0;
    std::array<Pad, 4> pads{};
    std::array<MovieControls, 4> controls{};
    unsigned desktop = 0;
};

MovieMode g_movie = MovieMode::Off;  // configured before boot
std::mutex g_movie_lock;
std::ofstream g_record;
std::vector<InputFrame> g_replay;
InputFrame g_sample;
size_t g_frame = 0;
MovieTranslator g_translate = nullptr;
bool g_source = false;
std::mutex g_poll_lock;  // serialize side effects with Swap, independent of markers

unsigned LivePorts() {
    std::lock_guard lock(g_lock);
    unsigned mask = 1;  // the desktop virtual pad always occupies port zero
    for (unsigned port = 1; port < 4; ++port)
        if (g_pads[port]) mask |= 1u << port;
    return mask;
}

bool ReadReplay(std::istream& file) {
    std::string line;
    if (!std::getline(file, line)) return false;
    if (line.ends_with('\r')) line.pop_back();
    g_source = line == "XBER_INPUT 2";
    if (g_source ? !g_translate : line != "XBER_INPUT 1") return false;
    while (std::getline(file, line)) {
        std::istringstream row(line);
        std::string type;
        size_t frame;
        if (!(row >> type >> frame)) return false;
        if (type == "frame") {
            unsigned ports;
            if (!(row >> ports) || frame != g_replay.size() || ports > 15) return false;
            g_replay.emplace_back().ports = ports;
        } else {
            if (g_replay.empty() || frame != g_replay.size() - 1) return false;
            if (type == "pad") {
                auto& sample = g_replay.back();
                unsigned port, connected, buttons;
                if (!(row >> port >> connected >> buttons) || port >= 4 || connected > 1 ||
                    buttons > UINT16_MAX || (sample.sampled & (1u << port))) return false;
                Pad& p = sample.pads[port];
                p.connected = connected != 0;
                p.buttons = uint16_t(buttons);
                for (auto& value : p.analog) {
                    unsigned n;
                    if (!(row >> n) || n > UINT8_MAX) return false;
                    value = uint8_t(n);
                }
                if (!(row >> p.lx >> p.ly >> p.rx >> p.ry)) return false;
                sample.sampled |= 1u << port;
            } else if (g_source && type == "desktop") {
                auto& sample = g_replay.back();
                unsigned port;
                if (!(row >> port) || port >= 4 || !(sample.sampled & (1u << port)) ||
                    (sample.desktop & (1u << port))) return false;
                auto& c = sample.controls[port];
                if (!(row >> c.actions >> c.flags >> c.dx >> c.dy) ||
                    !std::isfinite(c.dx) || !std::isfinite(c.dy)) return false;
                sample.desktop |= 1u << port;
            } else if (type != "mark") {
                return false;
            }
        }
        row >> std::ws;
        if (!row.eof()) return false;
    }
    return file.eof() && !file.bad() && !g_replay.empty();
}

void FlushRecording() {
    if (!g_record.is_open()) return;
    if (!g_record.flush()) {
        LOGE("input: write failed at frame %zu; recording stopped", g_frame);
        g_record.close();
    }
}

void WriteFrame() {
    g_sample = {};
    g_sample.ports = LivePorts();
    if (g_record.is_open())
        g_record << "frame " << g_frame << ' ' << g_sample.ports << '\n';
    FlushRecording();
}

void AddPad(SDL_JoystickID id) {
    for (SDL_Gamepad* pad : g_pads)
        if (pad && SDL_GetGamepadID(pad) == id) return;
    SDL_Gamepad** slot = std::find(std::begin(g_pads), std::end(g_pads), nullptr);
    if (slot == std::end(g_pads)) return;
    *slot = SDL_OpenGamepad(id);
    const char* name = *slot ? SDL_GetGamepadName(*slot) : SDL_GetError();
    LOGI("input: controller %d %s: %s", int(slot - g_pads) + 1, *slot ? "plugged in" : "failed to open", name ? name : "");
}

void RemovePad(SDL_JoystickID id) {
    for (int i = 0; i < 4; i++) {
        if (!g_pads[i] || SDL_GetGamepadID(g_pads[i]) != id) continue;
        SDL_CloseGamepad(g_pads[i]);
        g_pads[i] = nullptr;
        LOGI("input: controller %d unplugged", i + 1);
    }
}

}  // namespace

void Init() {
    // WGI reads the triggers apart and HIDAPI takes PlayStation and Switch pads. Reads come from the guest's threads,
    // so SDL's own thread takes the device notices.
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
    SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
    SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, "0");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        LOGE("input: SDL failed to start, no controllers: %s", SDL_GetError());
        return;
    }
    int v = SDL_GetVersion();
    LOGI("input: SDL %d.%d.%d", SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v), SDL_VERSIONNUM_MICRO(v));
    std::lock_guard lock(g_lock);
    g_sdl = true;
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        for (int i = 0; i < count; i++) AddPad(ids[i]);
        SDL_free(ids);
    }
}

// Called by the SDL window event loop. Guest polling must never pump or consume
// window events: SDL video event processing belongs to the main thread.
void DeviceChanged(uint32_t id, bool added) {
    std::lock_guard lock(g_lock);
    if (!g_sdl) return;
    if (added) AddPad(SDL_JoystickID(id));
    else RemovePad(SDL_JoystickID(id));
}

void SetMovieTranslator(MovieTranslator translate) { g_translate = translate; }
bool ReplayingSource() { return g_movie == MovieMode::Replay && g_source; }

bool InitRecording() {
    const char* record = std::getenv("XBE_INPUT_RECORD");
    const char* replay = std::getenv("XBE_INPUT_REPLAY");
    if (record && !*record) record = nullptr;
    if (replay && !*replay) replay = nullptr;
    if (record && replay) {
        LOGE("input: set only one of XBE_INPUT_RECORD and XBE_INPUT_REPLAY");
        return false;
    }
    if (replay) {
        std::ifstream file(std::filesystem::path(reinterpret_cast<const char8_t*>(replay)));
        if (!ReadReplay(file)) {
            LOGE("input: invalid or unreadable replay: %s", replay);
            return false;
        }
        g_movie = MovieMode::Replay;
        LOGR("input: replaying %zu frames from %s", g_replay.size(), replay);
    } else if (record) {
        g_record.open(std::filesystem::path(reinterpret_cast<const char8_t*>(record)));
        if (!g_record) {
            LOGE("input: cannot open recording: %s", record);
            return false;
        }
        g_source = g_translate != nullptr;
        g_record << (g_source ? "XBER_INPUT 2\n" : "XBER_INPUT 1\n")
                 << std::setprecision(std::numeric_limits<float>::max_digits10);
        WriteFrame();
        if (!g_record) return false;
        g_movie = MovieMode::Record;
        LOGR("input: recording to %s (F4 marks the current frame)", record);
    }
    return true;
}

void AdvanceFrame() {
    if (g_movie == MovieMode::Off) return;
    std::lock_guard poll(g_poll_lock);
    std::lock_guard lock(g_movie_lock);
    ++g_frame;
    g_sample = {};
    if (g_movie == MovieMode::Record) WriteFrame();
    else if (g_frame == g_replay.size()) LOGR("input: replay ended at frame %zu; returning neutral input", g_frame);
}

void MarkRecording() {
    if (g_movie != MovieMode::Record) return;
    std::lock_guard lock(g_movie_lock);
    if (!g_record.is_open()) return;
    g_record << "mark " << g_frame << '\n';
    FlushRecording();
    if (g_record.is_open()) LOGR("input: marked frame %zu", g_frame);
}

bool AnyController() {
    std::lock_guard lock(g_lock);
    if (!g_sdl) return false;
    for (SDL_Gamepad* pad : g_pads)
        if (pad) return true;
    return SDL_HasGamepad();
}

bool Connected(int port) {
    if (port < 0 || port >= 4) return false;
    if (g_movie == MovieMode::Off) {
        std::lock_guard lock(g_lock);
        return port == 0 || g_pads[port] != nullptr;
    }
    std::lock_guard lock(g_movie_lock);
    const auto& frame = g_movie == MovieMode::Record ? g_sample
        : g_replay[std::min(g_frame, g_replay.size() - 1)];
    return frame.ports & (1u << port);
}

GamepadStyle ConnectedGamepadStyle(int port) {
    if (port < 0 || port >= 4) return GamepadStyle::Unknown;
    std::lock_guard lock(g_lock);
    SDL_Gamepad* pad = g_pads[port];
    if (!pad) return GamepadStyle::Unknown;
    switch (SDL_GetGamepadType(pad)) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
        return GamepadStyle::PlayStation;
    default:
        return GamepadStyle::Xbox;
    }
}

static Pad PollLive(int port) {
    Pad p;
    {
        std::lock_guard lock(g_lock);
        if (SDL_Gamepad* pad = port >= 0 && port < 4 ? g_pads[port] : nullptr) {
            p.connected = true;
            constexpr SDL_GamepadButton kButtons[] = {
                SDL_GAMEPAD_BUTTON_DPAD_UP,   SDL_GAMEPAD_BUTTON_DPAD_DOWN,  SDL_GAMEPAD_BUTTON_DPAD_LEFT,
                SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_START,     SDL_GAMEPAD_BUTTON_BACK,
                SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK};
            for (int i = 0; i < 8; i++) p.buttons |= uint16_t(SDL_GetGamepadButton(pad, kButtons[i]) << i);
            // A B X Y black white
            constexpr SDL_GamepadButton kAnalog[] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
                                                     SDL_GAMEPAD_BUTTON_WEST,  SDL_GAMEPAD_BUTTON_NORTH,
                                                     SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER};
            for (int i = 0; i < 6; i++) p.analog[i] = SDL_GetGamepadButton(pad, kAnalog[i]) ? 0xFF : 0;
            auto axis = [&](SDL_GamepadAxis a) { return int(SDL_GetGamepadAxis(pad, a)); };
            // 0 to 32767 into 0 to 255
            p.analog[6] = uint8_t(std::max(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), 0) >> 7);
            p.analog[7] = uint8_t(std::max(axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), 0) >> 7);
            // SDL's sticks have y down
            // not plain negation: -32768 has no positive
            p.lx = int16_t(axis(SDL_GAMEPAD_AXIS_LEFTX));
            p.ly = int16_t(-1 - axis(SDL_GAMEPAD_AXIS_LEFTY));
            p.rx = int16_t(axis(SDL_GAMEPAD_AXIS_RIGHTX));
            p.ry = int16_t(-1 - axis(SDL_GAMEPAD_AXIS_RIGHTY));
        }
    }
    if (port == 0) {
        const bool active = p.buttons || std::any_of(std::begin(p.analog), std::end(p.analog),
            [](uint8_t value) { return value > 24; }) ||
            std::abs(int(p.lx)) > 7500 || std::abs(int(p.ly)) > 7500 ||
            std::abs(int(p.rx)) > 7500 || std::abs(int(p.ry)) > 7500;
        if (active) PreferController();
        const Pad desktop = DesktopPad();
        if (!p.connected || desktop.buttons || desktop.lx || desktop.ly ||
            std::any_of(std::begin(desktop.analog), std::end(desktop.analog),
                        [](uint8_t value) { return value != 0; })) p = desktop;
    }
    if (!g_source && app::kGame.pad) app::kGame.pad(port, p);
    return p;
}

Pad Poll(int port) {
    if (g_movie == MovieMode::Off) return PollLive(port);
    if (port < 0 || port >= 4) return {};
    std::lock_guard poll(g_poll_lock);
    std::unique_lock lock(g_movie_lock);
    const unsigned bit = 1u << port;
    if (g_sample.sampled & bit) return g_sample.pads[port];
    Pad p;
    MovieControls controls;
    if (g_movie == MovieMode::Replay) {
        const auto& frame = g_replay[std::min(g_frame, g_replay.size() - 1)];
        if (g_frame < g_replay.size() && (frame.sampled & bit)) {
            p = frame.pads[port];
            controls = frame.controls[port];
        } else {
            p.connected = (frame.ports & bit) != 0;
        }
        if (g_source) {
            lock.unlock();
            g_translate(port, p, controls, true);
            lock.lock();
        }
    } else {
        lock.unlock();
        p = PollLive(port);
        const Pad source = p;
        if (g_source) g_translate(port, p, controls, false);
        lock.lock();
        if (g_record.is_open()) {
            g_record << "pad " << g_frame << ' ' << port << ' ' << source.connected << ' ' << source.buttons;
            for (auto value : source.analog) g_record << ' ' << unsigned(value);
            g_record << ' ' << source.lx << ' ' << source.ly << ' ' << source.rx << ' ' << source.ry << '\n';
            if (controls.actions || controls.flags || controls.dx || controls.dy)
                g_record << "desktop " << g_frame << ' ' << port << ' ' << controls.actions << ' '
                         << controls.flags << ' ' << controls.dx << ' ' << controls.dy << '\n';
            FlushRecording();
        }
    }
    g_sample.pads[port] = p;
    g_sample.sampled |= bit;
    return p;
}

// the motors run until set again
void Rumble(int port, uint16_t left, uint16_t right) {
    if (app::kGame.rumble) app::kGame.rumble(port, left, right);
    std::lock_guard lock(g_lock);
    if (port >= 0 && port < 4 && g_pads[port]) SDL_RumbleGamepad(g_pads[port], left, right, 0);
}

}  // namespace input
