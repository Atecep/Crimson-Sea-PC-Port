<p align="center">
  <img src="docs/images/cover.png" alt="Crimson Sea PC Port" width="100%">
</p>

# Crimson Sea PC Port

**An unofficial native PC port of Crimson Sea (2002) for Windows and Linux, including Steam Deck.**

![Windows x64](https://img.shields.io/badge/Windows-x64-0078D4?style=flat-square)
![Linux x64](https://img.shields.io/badge/Linux-x64-FCC624?style=flat-square)
![Steam Deck Compatible](https://img.shields.io/badge/Steam%20Deck-Compatible-1a9fff?style=flat-square)

![Vulkan](https://img.shields.io/badge/Renderer-Vulkan-AC162C?style=flat-square)
![MIT License](https://img.shields.io/badge/MIT%20License-7c3aed?style=flat-square)

Experience the original Xbox game with enhanced graphics, native widescreen support, a modern free camera, redesigned PC controls and sharper text throughout the game. Keep the original gameplay experience with Classic controls or switch to Modern for a more contemporary way to play.

Powered by XBER-Cross and static recompilation. No emulator required. Bring your own original European (EU/PAL) Xbox game disc image.

**[Download](https://github.com/Atecep/Crimson-Sea-PC-Port/releases) · [Installation](#installation) · [Known Issues](#current-status--known-issues) · [Report a Bug](https://github.com/Atecep/Crimson-Sea-PC-Port/issues)**

## Key Features

### Enhanced Graphics

- **High-resolution rendering:** up to 4K output in widescreen and 5120×2160 in ultrawide with adjustable internal rendering resolution (50–200%).
- **Native widescreen:** original 4:3, 16:9 and 21:9 ultrawide Hor+ support, without stretching the image.
- **Improved shadows:** higher-resolution shadow maps.
- **SMAA anti-aliasing:** smoother edges with minimal loss of image detail.
- **AMD FidelityFX CAS:** adjustable image sharpening.
- **Anisotropic filtering:** up to 16× for sharper textures at oblique angles.
- Windowed, borderless and fullscreen modes, VSync and an optional FPS counter.

### Performance

- Reduced CPU rendering overhead and texture processing stalls.
- In v0.8.2 Linux benchmarks at 2560×1440, average performance improved by approximately 48.5% in combat with comparable rendering workloads and 58.9% across the tested gameplay sequence. Results vary by hardware and scene.
- Gameplay remains capped at 60 FPS to preserve original game timing.

### Classic & Modern Controls

Two control schemes, designed for both keyboard and mouse and controllers.

| Classic | Modern |
| --- | --- |
| Original Xbox movement and camera behavior | Independent 360° camera with camera-relative movement |
| Original combat mechanics | Directional sword attacks, jumping and dodging |
| Traditional targeting and aiming | Toggle lock-on, target switching and automatic target reacquisition |
| Original gameplay feel | Movement while firing and mouse/right-stick manual aiming |

Directional dodging takes priority over gunfire and sword attacks in Modern mode. Modern also offers a choice between a free camera and a camera that follows the locked-on target.

### Full Input Customization

- Fully remappable keyboard, mouse and controller controls.
- Separate Classic and Modern binding profiles.
- Primary and secondary keyboard/mouse bindings.
- Adjustable camera sensitivity, axis inversion, controller deadzones and vibration.
- Dynamic keyboard/mouse, Xbox 360 and PlayStation button prompts.
- Tutorial icons and instructions adapt to the active input device, control scheme and custom bindings in all three supported languages.

### Enhanced Interface

- HD typography for sharper menus, HUD text, dialogue and subtitles.
- High-resolution input icons in the remapping menus.
- PC settings integrated into the original game's Options menus, including during gameplay.
- English, French and German language support.
- Persistent settings and save data.

## Screenshots

<p align="center">
  <img src="docs/images/gameplay_01.png" alt="Widescreen ranged combat" width="49%">
  <img src="docs/images/gameplay_02.png" alt="Sword combat" width="49%">
</p>

<p align="center">
  <img src="docs/images/graphics.png" alt="Display and graphics settings" width="85%">
</p>

<p align="center">
  <img src="docs/images/keyboard.png" alt="Keyboard and mouse remapping" width="49%">
  <img src="docs/images/controls.png" alt="Controller settings and remapping" width="49%">
</p>

## Installation

> **Required game version: Crimson Sea for the original Xbox, European (EU/PAL) release.**
> North American (NTSC-U) and Japanese (NTSC-J) versions have not been validated and are not currently supported. No original game disc image is included.

### Standalone

1. Download the appropriate Windows `.zip` or Linux `.tar.xz` package from [GitHub Releases](https://github.com/Atecep/Crimson-Sea-PC-Port/releases).
2. Extract the entire archive to a writable folder.
3. Place your European game ISO in the `assets/` folder as `Crimson Sea.iso`.
4. Launch `CrimsonSea.exe` on Windows or `./CrimsonSea` on Linux.

The first launch recompiles the game locally. Subsequent launches reuse the compiled module. Keep your ISO available.

**Upgrading from v0.8.0 or v0.8.1** — Extract the entire new package into a writable folder and keep your existing `assets/` and `userdata/` folders alongside the executable. The first launch of v0.8.2 automatically recompiles the game for the new runtime. Your saves and settings stay in place. You do not need to clear the cache manually.

### Steam Deck

The native Linux package is intended to run on Steam Deck without Proton.

1. Download and extract the Linux package in Desktop Mode.
2. Place your supported game ISO in `assets/` as `Crimson Sea.iso`.
3. Add `CrimsonSea` to Steam as a non-Steam game, without forcing a compatibility tool.
4. Return to Gaming Mode and launch the game.

**Suggested starting settings:**

| Setting | Recommended value |
| --- | --- |
| Resolution | 1280 × 720 |
| Aspect ratio | 16:9 |
| Frame rate | 60 FPS |
| Internal render scale | 100% |
| Anti-aliasing | SMAA |
| Display mode | Fullscreen |

### Supported Disc

The port was developed and tested with the European (EU/PAL) release of Crimson Sea. The original game executable must match the supported version. For exact disc size and verification hashes, see [technical disc information](BUILDING.md#supported-disc-and-first-launch).

## System Requirements

| Component | Current target |
| --- | --- |
| Windows | Windows 11 (64-bit) |
| Linux | 64-bit Linux, glibc 2.35 or newer |
| CPU | x86-64-v2 or newer |
| GPU | Vulkan 1.2-compatible GPU and drivers |

Linux also requires the system C++ runtime, zlib and the Vulkan loader. A definitive minimum hardware specification has not yet been established.

## Current Status & Known Issues

The v0.8.2 changes have been tested on Linux. The previous v0.8.1 release was tested on Windows and Linux; native Windows and Steam Deck validation of v0.8.2 is pending. Testing has covered the opening sections and combat in Quest 01. Full campaign compatibility is still to be verified.

- Gameplay is capped at 60 FPS to preserve the original game timing.
- Modern manual aim is stationary; normal firing supports movement.
- Text embedded in original videos and some textures retains its original resolution.

Bug reports are welcome through [GitHub Issues](https://github.com/Atecep/Crimson-Sea-PC-Port/issues). Include your operating system, GPU, mission, steps to reproduce the issue and the relevant log (`logs/crimson-sea.log` or `logs/guest-build.log` for first-launch problems), located in your data profile. Remove personal information before attaching logs. Do not upload original game files or generated game code.

## Building from Source

See [BUILDING.md](BUILDING.md) for compilation instructions and technical requirements.

## Credits & Licenses

- **KOEI** and the original Crimson Sea development team for the game.
- **XBER-Cross**, the cross-platform runtime and recompilation SDK powering this port.
- [XboxXBERecomp](https://github.com/TGP482/XboxXBERecomp) by TGP482.
- [50 Cent: Bulletproof PC Port](https://github.com/Atecep/50Cent-Bulletproof-PC-Port) for shared technology and infrastructure.

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party credits and licensing information.

This is an independent fan project and is not affiliated with or endorsed by the original game's rights holders. Crimson Sea and its associated trademarks belong to their respective owners.
