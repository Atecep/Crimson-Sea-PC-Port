# Provenance

The shared host was imported from the tracked `sdk/linux` subtree of 50 Cent: Bulletproof PC Port at `c242e9fd878862977f7daeb27f282ed4864b7245`. That subtree traces its initial Linux implementation to the Bustin' Out branch snapshot `adc40ab688be14da932514bd9f6f59a29dab3c65`. The port also records `cc9edda3a821a4204dc28783f429b88a27ade4f9` as its earlier Windows SDK baseline. The Linux branch snapshot is recorded by provenance and is absent from the official clone's fetched refs.

The XBER-Cross branch descends directly from upstream main `fdcca145d4148c0e104ee2ad777c7a10fe0addc7`. The freestanding guest headers and XDK metadata were copied from that upstream checkout. The 5849 files match the reference port's copies. The upstream license and notices are at the repository root. The imported snapshot's notices and the port contributors' MIT license are here.

The source port's licensing audit flags surviving changes with incomplete file-level provenance. Keep its import inventory and ownership review in scope before distributing. The SDK signature tables consist of derived data with recorded upstream provenance. Treat a game's scanner-generated addresses and ABI overrides as local title inputs.

## Bulletproof v0.8.2 synchronization

The synchronization applies the reusable changes between `c242e9fd878862977f7daeb27f282ed4864b7245` and `ed231bc2a600420ba5fa74d7195cf7b8a33e3ad6` from the local 50 Cent port. The runtime and focused tests came from `sdk/linux/runtime` and `tests` at that revision. The SMAA reference shader and lookup tables came from the port's `sdk/linux/runtime/gpu/smaa/`. Their embedded MIT notices identify the SMAA authors. The copies normalize trailing whitespace and encode the shader as UTF-8 for the SDK compiler inputs. See the [synchronization record](../validation/PORT-SYNC-082.md) for adaptations, exclusions and validation.

## Bulletproof v0.8.4 synchronization

The comparison starts at the port's `ed231bc2a600420ba5fa74d7195cf7b8a33e3ad6` and follows the v0.8.4 release `e6fd8330b23ed8d5b809ae922669272689d10079` through the local checkout's `d8c6efa45dc3a4c532b6dda592294e10de099277`. The CAS algorithm headers and Vulkan adapter came from the v0.8.4 release. The headers retain their AMD and original contributor notices and normalize trailing whitespace. The mouse trace adapts the uncommitted `sdk/linux/runtime/core/desktop_input.cpp` change observed at the latter revision. See the [synchronization record](../validation/PORT-SYNC-084.md).

## Upstream Sync Expansion (`fdcca14..3fa3bd9`)

Selective, subsystem-by-subsystem integration of MIT-licensed code from [XboxXBERecomp](https://github.com/TGP482/XboxXBERecomp) (`Copyright (c) 2026 TGP482`) at final audited revision `3fa3bd953859e4b6b3ae46e7d7f89978265fa8fd`:

- **Phases 0–2:** portable ABI 3 (`int 0x2D` `d7c4a90` + `apu::ReadMmio8/16/32`), recompiler fixes (`9c3f914`, `556938e`, `a1d8585`, `a8781c4`, `dcb0e4e`), symbol scanner (`654f767`, `ff2a76f`, `c949321`, `f3318c2`, `ca7d844`, `5708795`, `7c6e080` without nearest-build fallback), 19 XDK metadata builds (`3911..5849` + `5849/ltcg_1..4.toml` preserving Cross's 5 local 5849 XTLIDs), kernel/memory/logging (`6040a8a`, `acda8da`, `f9bbc3e`, `4290c2e`, `74d8441`).
- **Phase 3 (Vulkan & D3D8 HLE):** coherence, shader combiners, HILO dot4, signed textures, UV clamp, `RangeMapped`, `Lock2`, `TargetMips`, shrunk `DepthCopy`, depth-as-color preserving Cross's split-rounding non-inverted W-buffer, `VK_EXT_custom_border_color`, YUV overlays, `GetProjectionViewportMatrix`.
- **Phase 4 (DirectSound & DSP):** `downmix.h`, `resampler.h`, `voice_filter.h`, `voice_lfo.h`, `voice_envelope.h`, `library_table.h`, `hrtf.h`, `dsp_image.{h,cpp}` (taken strictly from final `3fa3bd9`, never `e1af2b1`), and `sub_filter.h` — all pure portable C++ with scalar fallbacks and zero embedded proprietary XDK tables/constants.
- **Phase 5 (Modern features & tools):** `colour_blind.h` (Machado 2009 + Fidaner daltonize, `012e8a5`/`9fe39bb`), `guest_time.cpp` (`090e822`), `focus_pause.cpp` (`d436087`), `xbe_symbols --update` (`3756ce0`), and Zydis / Vulkan-Headers notices (`24bf7bf`).

See `validation/UPSTREAM-SYNC-EXPANSION-SUMMARY.md` and `validation/UPSTREAM-SYNC-TRACKING.md` for full traceability.
