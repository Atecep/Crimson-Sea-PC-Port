# Bulletproof v0.8.4 synchronization

Compared the source revisions recorded in [the import history](../cross/IMPORT.md) against XBER-Cross `bulletproof-v0.8.2-sync-linux` (`93df916`). The original 50 Cent checkout was read-only during this work.

| Area | Finding and adaptation |
| --- | --- |
| FidelityFX CAS and SMAA | Cross already had the tested SMAA passes and an earlier sharpening filter. The new AMD CAS pass replaces that filter and runs after SMAA when both are enabled. It keeps the existing settings, snapshots the scene before sampling, preserves source alpha and bounds the strength to 0–100%. The CAS and SMAA passes share Vulkan pipeline setup. Ordinary blits keep the existing descriptor range handling. |
| Relative input | Cross already disables SDL's relative system scaling and accumulates relative deltas for title consumers. The existing `MouseRate` helper estimates a rate using elapsed time and applies linear gain before clamping. The upstream release range has no new raw-mouse implementation. |
| Mouse diagnostics | The working-tree change in the local port gates its camera trace on `XBE_MOUSE_TRACE` and logs after unlocking. Cross snapshots and clears deltas under its mutex and logs a consumed, non-zero delta after releasing it. Unset the variable to disable tracing. The source change was uncommitted at the observed revision. Its diff SHA-256 was `8326b327f4d1d906cc54d41c5cd38df2eec12149338bd69ba2b3318c66b6701c`. |
| Build and distribution | The SDK embeds CAS's licensed sources alongside SMAA through the same configure-time path. The port's package changes add a Bulletproof RecompLauncher manifest, verify that file and pin line endings for that manifest and a title font license. Those changes depend on title files. |
| Renderer and stability review | The remaining presentation changes implement the 50 Cent camera culling, legal screens, loading artwork and FMV aspect rules in title source. The upstream range contains no separate generic runtime stability or performance patch beyond the Vulkan post-processing changes. Cross's shader binding fixes, aspect policy and portable guest loading remain in use. |

The title's walking modifier, camera and gameplay hooks, addresses, settings menus, RecompLauncher manifest and resources stay outside the SDK.

## Validation

- Linux x86-64 Release, Clang 23.1.5, LLD and glslang. CTest passed 13/13 in the synthetic portable build and 12/12 in the private 50 Cent build.
- The desktop tests verify accumulation and clearing of relative deltas, rejection of touch-generated motion, linear gain before saturation and the same rate estimate at 30 and 120 updates/s. The trace test has the logger re-enter the desktop input API, which would block if logging still held the input mutex.
- Both CAS stages and all six SMAA stages compiled through the SDK. The cached shaders from the 50 Cent run passed `spirv-val --target-env vulkan1.2`.
- The graphical checks use SDL Wayland, a 2560×1440 Vulkan swapchain on RADV/Radeon RX 9070 XT, the SDL dummy audio sink and the same private validation title. A local hook selects the test scene for post-processing. The original source port and its uncommitted mouse change remained untouched.
- Native Windows builds and execution, DXC, other GPU drivers, physical mouse behavior and longer gameplay were outside the completed checks. The Vulkan validation layer was unavailable. Evidence is under the ignored `out/port-sync-084/` directory.

| Wayland startup check | Guest captures | Result |
| --- | ---: | --- |
| v0.8.2 baseline, cold, old sharpening and SMAA | 12 | Clean exit at 82 s |
| v0.8.2 baseline, warm, old sharpening and SMAA | 6 | Clean exit at 22 s |
| v0.8.4 sync, warm, CAS and SMAA | 6 | Clean exit at 22 s |
| v0.8.4 sync, warm, CAS only | 6 | Clean exit at 22 s |
| v0.8.4 sync, repeated warm run with effects off | 6 | Clean exit at 22 s |
| v0.8.4 sync, repeated cold run with CAS and SMAA | 12 | Clean exit at 82 s |

The first cold CAS and SMAA run hit a SIGSEGV after presenting frames. The crash log reports a fault at the guest memory base plus `0x48`. Disassembly shows a plausible corresponding null dereference in the guest routine called from the stack recorded in the historical [Phase 2 fault](PHASE-2-CLOSE.md). The host module load address was unavailable for this failed run, so the exact faulting instruction and cause remain unconfirmed. The equivalent v0.8.2 and v0.8.4 test builds produced byte-identical guest modules. The cold repeat, the warm repeats and a 22-second warm launch under GDB did not reproduce the fault. The first effects-off run also stopped presenting shortly after startup and exited on request. Its repeat sustained presentation and exited cleanly.

The completed comparisons validate the startup and shader paths above. The observed one-off failures leave longer-term game stability open.
