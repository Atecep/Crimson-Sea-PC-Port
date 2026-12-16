# Bulletproof v0.8.2 synchronization

The local 50 Cent port's `ed231bc2a600420ba5fa74d7195cf7b8a33e3ad6` is the only commit after the original import `c242e9fd878862977f7daeb27f282ed4864b7245`. XBER-Cross retains its `phase2-validated-linux` baseline and the upstream history. All runtime changes live in `cross/`. See the [provenance record](../cross/IMPORT.md).

| Area | Integrated |
| --- | --- |
| Vulkan and shaders | Optional three-pass SMAA 1x High followed by bounded sharpening on a title-selected scene. The SDK embeds the reference shader at build time. SMAA reserves its descriptor slots before allocating shared constants. The renderer limits sampler anisotropy to the device's supported maximum. Titles can scope the override to qualifying world draws. |
| Input presentation | Optional per-frame prompt collection on the guest thread and display in the corresponding ImGui frame. Indexed texture overlays can supply a variant and a 1×, 2× or 4× scale. The SDK retains the existing unscaled callback and bounds allocations for scaled replacements. |
| Audio | Software amplitude, pitch and cutoff envelopes, DLS2 low-pass approximation, stream packet completion and release, and shared stream creation, rolloff and output routing helpers for title-side bindings. The inspector reports the corresponding HLE as partial. |
| Stability and diagnostics | Linux fatal signals record fault address and host instruction and stack pointers without taking logger locks. Release logs retain warnings and the previous session. Quit and Vulkan failure paths identify their cause. Linux preserves SDL's normal shutdown on SIGTERM. |
| Build and performance | The shader embedding moved from Bulletproof's root CMake file into the Cross SDK build entry point. No recompiler or dependency version changes were present in the source delta. The existing guest module cache and transactional binding logic remain in place. |

## Title-side exclusions

The game's mission and HUD addresses, overlays and glyph assets, controller artwork and font, button maps, FMV policy, black bars, intro skipping, FOV, corpse duration, menu state, and private DirectSound bindings stay in the title. Cross retains its aspect policy. The title decides which scene receives post-processing and implements its own UI and prompt content. The port's release workflows and packagers stage title assets and are outside this synchronization.

To opt in, a title can call `d3d::SharpenWorld` after drawing its scene and before drawing its HUD. Use `anti_aliasing = "smaa"` and `sharpening_percent` from the SDK settings if exposing these options. The default settings leave both effects off.

## Validation

- Linux x86-64 Release with Clang, LLD, Ninja and glslang. CTest passed 12/12 for the synthetic portable configuration and 11/11 for the private 50 Cent host. The suites exercise the mixer envelope and stream cancellation paths, the crash logger under lock contention, the shader bindings, and the existing synthetic cache recovery.
- The first shader audit exposed a glslang output with opaque image locals in SMAA. The adapter now binds the reference texture names to global descriptors. The regression compiles all six entries through the SDK and checks for opaque function storage. The six final cached modules also passed `spirv-val --target-env vulkan1.2`.
- Linux 50 Cent startup used SDL Wayland, the RADV driver on Radeon RX 9070 XT and a 2560×1440 swapchain. A private validation hook exercised SMAA and 40% sharpening at a startup presentation boundary. A separate private callback verified delivery of a prompt to the ImGui frame. The effects-off and effects-on runs wrote guest and host captures. The guest and shader outputs, local hooks, logs and audio captures remain ignored under `out/port-sync/`.
- The smoke test covers the tested startup path. Windows native build and execution, DXC, driver validation layers, scoped anisotropy and scaled-atlas behavior in live gameplay, physical input and audio fidelity remain unverified. The Vulkan validation layer was unavailable on the test host.

| Final 50 Cent startup | Result |
| --- | --- |
| Cold, SMAA and sharpening enabled | 65 translation units, module published at 55.219 s, 9 guest captures and clean exit at 85 s |
| Warm, effects enabled | Cache hit at 0.133 s, 5 guest captures and clean exit at 18 s |
| Warm comparison using the same executable | Median 58.0 FPS with the validation effect hook disabled and 57.05 FPS with it enabled |
| Warm mixer capture with effects enabled | 17.79 s, RMS 0.1014 using SDL's dummy audio device |

The final graphical runs emitted zero errors. Release logging surfaced existing guest cache-control and DirectSound audit warnings. The short FPS samples cover startup transitions and are insufficient for a general performance claim. Git integrity passed with `git fsck --full --strict`. The original title checkout stayed clean.
