# Building Crimson Sea PC Port v0.8.1

Run the commands below from the root of [Atecep/Crimson-Sea-PC-Port](https://github.com/Atecep/Crimson-Sea-PC-Port).
The project uses the bundled XBER-Cross SDK in `sdk/cross/`. No sibling
checkout is needed to build the game.

| Goal | Instructions | Output |
| --- | --- | --- |
| Build and play locally on Linux | [Static build](#linux-static-build) | `out/CrimsonSea` |
| Build the Linux host and recompiler | [Portable host](#linux-portable-host) | `build/host/` |
| Build and play locally on Windows | [Windows static build](#windows-static-build) | `out/CrimsonSea.exe` |
| Build and package portable Windows ZIP | [Windows portable host and ZIP](#build-the-windows-portable-host-and-zip) | Local ZIP |
| Build both distribution packages or create a draft | [GitHub Actions](#distribution-through-github-actions) | Workflow artifacts or a draft release |

**Validation status:** The v0.8.1 changes have been tested on Linux. The
previous v0.8.0 release packages were tested on Windows and Linux. Verify
the new distribution archives on their target platforms before publishing.
Full campaign compatibility remains to be verified.

## Build inputs

The static build translates the game during compilation. The portable build
compiles a native host and a recompiler. The packaged host translates the
player's own game on first launch.

| File | Source and use |
| --- | --- |
| `xdk/5120/layout.toml` | Tracked layout used by both builds. |
| `xdk/5120/crimson-sea.toml` | Tracked definitions for local metadata generation, validation and first-launch bindings. |
| `assets/Crimson Sea.iso` | Your original Xbox disc image. Both `build.sh` and `build.bat` can extract the executable from it. Keep the ISO available to play. |
| `assets/default.xbe` | Private executable extracted from the disc for the static build and metadata generation. |
| `config/game.toml` | Private, verified title metadata required to compile either target. |
| `xdk/5120/signatures.toml` | Private signatures generated locally from the XBE. The portable build does not use them. |

For a fresh checkout, the [Linux static build](#linux-static-build) or
[Windows static build](#windows-static-build) generates the private metadata
from the supported disc. If you already have the verified
`config/game.toml`, you can use it for either portable host without the ISO,
XBE or signature file. To build on another machine, transfer only that TOML
privately and put it at the same path. Local builds do not need GitHub secrets.

Keep private inputs out of source archives, logs and release packages. Never
copy the entire `xdk/` directory into a package.

## Local Linux x86-64 builds

Install CMake 3.25 or newer, Ninja, Git, Clang with C++23 support, LLD,
Python 3.11 or newer, and development packages for Vulkan, glslang and zlib.
CMake fetches the SDK's pinned versions of Zydis, toml++, Dear ImGui and SDL3.
The first configuration needs network access unless the sources are cached.

### Linux static build

Put the disc image at `assets/Crimson Sea.iso` or supply the extracted
`assets/default.xbe`. Close the game before updating the executable.

```bash
./build.sh
```

The script extracts the XBE if needed, builds the metadata tools when required
and runs `tools/validate_xdk5120.py` to generate missing inputs. It preserves
an existing `config/game.toml`. It builds in `build/native/`, updates
`out/CrimsonSea` and `out/icons/`, and links `out/assets` to the local assets
directory if the path is unused. Set `CMAKE_BUILD_PARALLEL_LEVEL` to change
the default of four parallel jobs.

The XBE alone is sufficient for compilation. At launch Crimson Sea also
needs its textures and other disc data. Keep the matching ISO in `assets/`
or use a complete extraction. If you move the checkout, verify that
`out/assets/Crimson Sea.iso` still resolves. A directory containing only
`default.xbe` now triggers the missing-game message instead of booting
with untextured grey rectangles.

With the ISO in place, run:

```bash
./out/CrimsonSea
```

### Linux portable host

With the verified `config/game.toml` in place, build the host and recompiler.

```sh
cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DXBE_SHADER_BACKEND=glslang -DCRIMSON_PORTABLE_ONLY=ON
cmake --build build/host --target CrimsonSea_portable xbe_recomp
```

The outputs are `build/host/CrimsonSea_portable` and `build/host/xbe_recomp`.
A playable portable folder also needs the first-launch compiler, runtime
dependencies and resources. The Linux distribution job stages these separately.

## Local Windows x86-64 build

Use `build.bat` for the static executable and `tools/ci/build-windows.ps1`
for the portable package.

### Windows prerequisites

- Windows x64, Git, CMake 3.25 or newer, Ninja and Python 3.11 or newer
  (validated locally with Python 3.12).
- Visual Studio 2022 or its Build Tools with **Desktop development with C++**,
  the MSVC v143 x64 tools (validated with **14.44**) and Windows SDK
  **10.0.26100.0**.
- LLVM (`clang.exe`, `clang++.exe`, `lld-link.exe`, `llvm-nm.exe` and
  `llvm-readobj.exe`) in `%ProgramFiles%\LLVM\bin` (validated locally with
  LLVM **23.1.6** for `build.bat`; `tools/ci/build-windows.ps1` requires LLVM
  **20.1.8** and PowerShell **7.3+**).
- Network access on the first run to fetch the pinned dependencies via
  [fetch_sources.py](tools/ci/fetch_sources.py) and the checksum-verified DXC
  v1.9.2609 release ZIP, plus a Vulkan 1.2 driver to play.
- For the portable CI script only: the verified private `config\game.toml` from
  [Build inputs](#build-inputs) and the Visual Studio x64 VC143 redistributable
  files (`msvcp140.dll`, `vcruntime140.dll` and `vcruntime140_1.dll`, version
  14.44.35211.0 or newer in the 14.x series) under
  `VCToolsRedistDir\x64\Microsoft.VC143.CRT`.

### Windows static build

Put the disc image at `assets\Crimson Sea.iso` or supply the extracted
`assets\default.xbe`. Close the game before updating the executable.

```bat
build.bat
```

The script initializes the Visual Studio 2022 x64 environment (`vswhere.exe`
and `vcvars64.bat`), prepends `%ProgramFiles%\LLVM\bin` to `PATH`, fetches
pinned dependency sources into `build\deps\` (including the DXC v1.9.2609
release ZIP and `vulkan-1.lib`), extracts `assets\default.xbe` via
`tools\disc.cpp` if needed, builds `xbe_symbols` and `xbe_recomp` and runs
`tools\validate_xdk5120.py` when metadata is missing, builds `CrimsonSea.exe`
in `build\native\`, and stages a playable installation in `out\` (`CrimsonSea.exe`,
`dxcompiler.dll`, `dxil.dll`, app-local VC143 CRT DLLs, `out\icons\`, and a
directory junction `out\assets` pointing to `assets`). Set
`CMAKE_BUILD_PARALLEL_LEVEL` to change the default of four parallel jobs.

With the ISO in place, run:

```bat
.\out\CrimsonSea.exe
```

### Build the Windows portable host and ZIP

Open PowerShell 7 in the checkout root. Use a fresh work directory for each
full run because the dependency fetcher creates new source directories.
The following example uses the checksum-verified DXC release ZIP.

```powershell
$title = (Resolve-Path -LiteralPath '.\config\game.toml').Path
$work = Join-Path $PWD 'build\windows-portable'
.\tools\ci\build-windows.ps1 -Work $work -Title $title -DxcMode release-zip
```

Alternatively, with Visual Studio 2022 x64 environment variables initialized,
LLVM on `PATH`, and dependencies staged in `build\deps\`, you can configure and
build the portable host and first-launch recompiler directly:

```bat
cmake -S . -B build\portable -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ ^
  -DCMAKE_C_FLAGS=-march=x86-64-v2 -DCMAKE_CXX_FLAGS=-march=x86-64-v2 ^
  -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld ^
  -DXBE_SHADER_BACKEND=dxc -DXBE_DXC_ROOT="%CD:\=/%/build/deps/dxc" ^
  -DVulkan_INCLUDE_DIR="%CD:\=/%/build/deps/vulkan-headers/include" ^
  -DVulkan_LIBRARY="%CD:\=/%/build/deps/vulkan-1.lib" ^
  -DFETCHCONTENT_SOURCE_DIR_ZYDIS="%CD:\=/%/build/deps/zydis-src" ^
  -DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS="%CD:\=/%/build/deps/tomlplusplus-src" ^
  -DFETCHCONTENT_SOURCE_DIR_IMGUI="%CD:\=/%/build/deps/imgui-src" ^
  -DFETCHCONTENT_SOURCE_DIR_SDL3="%CD:\=/%/build/deps/sdl3-src" ^
  -DCRIMSON_PORTABLE_ONLY=ON -DCRIMSON_PORTABLE_CONFIG="%CD:\=/%/config/game.toml"
cmake --build build\portable --target CrimsonSea_portable xbe_recomp --parallel 4
```

To build DXC from the pinned source instead, use `-DxcMode source` with
a fresh work directory. This is the script and workflow default. It runs
[build-dxc.ps1](tools/ci/build-dxc.ps1) using MSVC and Ninja.

The script configures Ninja in Release mode with Clang targeting the MSVC
ABI, `CRIMSON_PORTABLE_ONLY=ON`, `CRIMSON_PORTABLE_CONFIG` pointing to
`$title`, and `XBE_SHADER_BACKEND=dxc`. It supplies the resolved DXC,
Vulkan and dependency paths to CMake. After a successful configuration,
the host and recompiler build step can be repeated in the same configured
x64 toolchain environment.

```powershell
$build = Join-Path $work 'build'
cmake --build $build --target CrimsonSea_portable xbe_recomp --parallel 4
```

This incremental command only rebuilds the two targets. The full script
also runs [the Windows packager](tools/windows/package_portable.ps1) and
[package audit](tools/ci/audit_package.py).

| Output relative to `$work` | Purpose |
| --- | --- |
| `build\CrimsonSea_portable.exe` | Native Windows host |
| `build\xbe_recomp.exe` | First-launch recompiler |
| `dist\CrimsonSea-windows-x86_64.zip` | Complete portable package if the build and audit succeed |

To try the package, extract the whole ZIP to a writable directory, put the
supported ISO in `assets\` and launch `CrimsonSea.exe` from the extracted
folder. Keep the compiler and dependencies alongside the game.

## Distribution through GitHub Actions

The [manual workflow](.github/workflows/portable.yml) builds both platforms
from the same commit using the bundled SDK. Linux uses an Ubuntu 22.04
container on `ubuntu-24.04`. Windows uses `windows-2022` and the PowerShell
script described above. Dependency revisions are recorded in
[fetch_sources.py](tools/ci/fetch_sources.py), the DXC scripts and the
[Jammy image](tools/linux/Dockerfile.jammy).

The workflow adapts the 50 Cent: Bulletproof PC Port scripts at revision
`647fb0a1e653ff1e0e7618220bb000e665488037`. See the
[original license](sdk/cross/LICENSE.BULLETPROOF).

### Repository configuration

Maintainers can configure [Atecep/Crimson-Sea-PC-Port](https://github.com/Atecep/Crimson-Sea-PC-Port)
manually. Enable Actions and make sure the workflow is on the default branch.
Under **Settings → Environments**, create or review these environments.

| Environment | Configuration |
| --- | --- |
| `portable-build-inputs` | Restrict access to the protected release branch. Set the secret and variable below. |
| `draft-release` | Restrict access to the release branch and require approval if available. |

In `portable-build-inputs`, set the **secret** `CRIMSONSEA_TITLE_TOML_B64`
to the single-line Base64 encoding of the verified private title TOML.
Set the **variable** `CRIMSONSEA_TITLE_TOML_SHA256` to the SHA-256 digest
of the original file bytes, before encoding. No XDK signature secret is required.

The following optional commands perform the same two **remote configuration
writes** from Linux using an authenticated GitHub CLI. Skip them if you
configured the values in the web interface.

```bash
repo=Atecep/Crimson-Sea-PC-Port
base64 -w0 config/game.toml | gh secret set CRIMSONSEA_TITLE_TOML_B64 --repo "$repo" --env portable-build-inputs
gh variable set CRIMSONSEA_TITLE_TOML_SHA256 --repo "$repo" --env portable-build-inputs \
  --body "$(sha256sum config/game.toml | cut -d' ' -f1)"
```

### Run the workflow

Open [Portable builds and releases](https://github.com/Atecep/Crimson-Sea-PC-Port/actions/workflows/portable.yml)
and select **Run workflow**. Choose the release branch and one operation.

- **`build-only`** uploads artifacts for three days. The version is optional.
  If provided, it must match the CMake project version with a leading `v`.
- **`build-and-draft-release`** requires a matching version such as `v0.8.1`.
  The workflow rejects an existing tag or release for that version. Only
  the draft job requests `contents: write` for the automatic token. Check
  that repository policies permit it. Publishing the draft is manual.

The `windows_dxc` input selects `source` by default or `release-zip` for
a verified upstream binary. The v0.8.1 draft includes these files.

- `CrimsonSea-v0.8.1-linux-x86_64.tar.xz`
- `CrimsonSea-v0.8.1-windows-x86_64.zip`
- `CrimsonSea-v0.8.1-linux-gnu-sources.tar`
- `SHA256SUMS.txt`

From the directory containing all four files, verify the three archives
with `sha256sum -c SHA256SUMS.txt`.

### Private inputs and public packages

The workflow decodes the secret under `RUNNER_TEMP` and validates it before
invoking CMake. The host uses this metadata to generate native bindings.
[public_files.py](tools/ci/public_files.py) stages the shared public resources.
The packaged `compiler/config/game.toml` is a minimal first-launch configuration
derived exclusively from the tracked `crimson-sea.toml` definitions. The
validator checks that the public bindings match the host's. Both jobs audit
the packages before upload.

The Linux TAR contains a top-level `CrimsonSea/` folder. The Windows ZIP
uses the archive root. Each installation contains the executable, an empty
`assets/` directory, `icons/`, `compiler/`, `LICENSES/`, instructions, the
launcher manifest and platform dependencies. The host embeds the exit menu
sprites and starts without arguments.

## RecompLauncher

The [manifest](recomplauncher.json) follows the [launcher guide](https://recomplauncher.com/sdk-files/guide.md).
The shared packaging code places it beside `CrimsonSea` or `CrimsonSea.exe`.
The audit requires an exact copy of the tracked file. Keep the manifest in
source exports. Include `-source-` or `-sources.` in manually published source
archive names so the launcher can distinguish them from game packages.
The GNU archive already uses `-gnu-sources.tar`.

The launcher supports the extracted Linux TAR.XZ. Its guide also recommends
an AppImage of the same folder for direct distribution. The v0.8.1 workflow
uses TAR.XZ with an Ubuntu 22.04 baseline. It requires x86-64-v2, glibc 2.35
or newer and a compatible Vulkan driver.

### Supported disc and first launch

The supported game version is the **European (EU/PAL) release of Crimson Sea
for the original Xbox**. North American (NTSC-U) and Japanese (NTSC-J)
versions have not been validated and are not currently supported.

Technical reference for the tested European disc:

| Property | Value |
| --- | --- |
| ISO size | 7,825,162,240 bytes |
| ISO CRC32 | `2F697C8C` |
| `default.xbe` SHA-1 | `4f6db0de8694e0415b8dd849443b851b2b36c55f` |

These values were measured locally. The launcher also checks the disc for
`default.xbe`. The host verifies the executable against the SHA-1 above.

In Easy Setup, select your European game ISO and keep it available.
The launcher places the image at `assets/Crimson Sea.iso`. The port prepares
the game code on first launch and reuses the module while its cache key and
file remain valid. Updating the host or compiler can trigger recompilation.

### Portable ABI 4 and upgrades

The bundled SDK uses XBER-Cross `023a00c`. Build the host, recompiler,
guest headers and platform-specific bridge together. Both packages require
`compiler/portable_guest_module.cc`, `compiler/include/app/portable_guest_abi.h`
and `compiler/include/audio/apu_window.h`. Copy the generated
`CrimsonSea_portable_metadata/insn_hooks.inc` into `compiler/`.
Crimson Sea declares no instruction hooks. The manifest contains the zero
hash and macro defaults. Distribute the complete package without locally
generated guest modules or cache files.

Linux and Windows derive the ELF and PE keys from `kPortableGuestAbi`.
Both keys include the game image identifier, host executable and compiler
files. An ABI 2 key triggers automatic recompilation on the first launch.
Subsequent launches verify the key and module digest before loading
`guest/guest.so` on Linux or `guest/guest-<hash>.dll` on Windows.
No save or settings migration is required.

### Data and backups

The port uses the absolute path in `RECOMPLAUNCHER_DATA` when available.
CMake adapts the data path provider in the build tree and prevents migration
of external data into the managed profile. Standalone installations keep
`userdata/` beside the executable and look for the ISO under `assets/`.

| Path relative to `{data}` or `userdata/` | Contents |
| --- | --- |
| `settings.toml` | Port settings shared with Game Settings |
| `hdd/E/UDATA/4B4F0002/` | Player saves and metadata |
| `hdd/E/TDATA/4B4F0002/` | Original game configuration |
| `logs/` | Game and recompilation logs |
| `guest/`, `cache/` | Generated code and local caches |

The manifest includes the first three entries in backups. Change settings
while the game is closed. The 60 FPS cap is fixed. Preserve `recompdata/`
when manually updating a managed installation and `userdata/` for standalone use.

### Manifest and package checks

From the repository root, use Python 3.11 or newer with `jsonschema` installed.

```bash
curl -fsSL https://recomplauncher.com/schema/recomplauncher.json |
  python3 -c 'import json, jsonschema, sys; jsonschema.validate(json.load(open("recomplauncher.json", encoding="utf-8")), json.load(sys.stdin))'
python3 -B -m unittest discover -s tools/ci
```

In **Settings → Developers**, enable **Developer tools** and use **Add a build**
to select the extracted folder. Use **Check again** after changes. If this tab
is unavailable, use **Bring Your Games → Pick a Folder → Add Without Updates**
to exercise the player flow. Check ISO verification, first and cached launches,
settings in `logs/crimson-sea.log` and save persistence after a package update.

Before publication, confirm redistribution permissions for the icon packs
and sprites. After deliberately reviewing changes to the icons, refresh
the tracked inventory with `git ls-files -z icons | xargs -0 sha256sum > tools/ci/icons.sha256`.

## Updating the bundled SDK

[sdk/REVISION](sdk/REVISION) records the source commit. The snapshot includes
the runtime, tools, CMake files, licenses and provenance records. It excludes
other games' metadata tables and the upstream test suite. Crimson Sea's own
title metadata lives in `xdk/5120/`.

Only this maintenance procedure needs the sibling XBER-Cross checkout.
Start a dedicated Bash session at the repository root with a clean `sdk/`
directory. Replace the revision below with the desired commit. The commands
read only tracked files from that revision and preview the changes with rsync.

```bash
set -euo pipefail
test -z "$(git status --porcelain -- sdk/)"
revision=023a00c
source_dir=../XBER-Cross
commit=$(git -C "$source_dir" rev-parse --verify "$revision^{commit}")
mkdir -p build
stage=$(mktemp -d build/sdk-sync.XXXXXX)
git -C "$source_dir" archive "$commit" LICENSE THIRD_PARTY.txt SDK_VERSION \
  tools/LLVM-LICENSE.txt cross/{cmake,runtime,tools,LICENSE,LICENSE.BULLETPROOF,THIRD_PARTY.txt,IMPORT.md} \
  validation/PORT-SYNC-{082,084}.md | tar -xf - -C "$stage"
printf '%s\n' "$commit" > "$stage/REVISION"
rsync -rcni --delete "$stage/" sdk/
```

Review the preview before applying the update in the same session.
**`--delete` removes files from `sdk/` that are absent from the staged selection.**

```bash
rsync -rci --delete "$stage/" sdk/
git status --short -- sdk/
git diff --stat -- sdk/
```

Review license, dependency and first-launch file changes. Adjust the archive
selection if the upstream layout has changed. Check both platforms with
`build-only` before preparing a release.

The SDK now includes the Windows `CreateSymbolicLink` macro guard and
the `GameInfo::preparation_header` and `GameInfo::preparation_title` fields.
Keep the title-specific values in `src/game/game_info.cpp`.

Keep the local guard in `app/game_files.cpp` that skips an XBE-only folder
and continues searching for the disc image. In `xdk/d3d8.cpp`,
check that `DrawPushArrays` assigns the DMA address to `Stream::data`
and the declaration type to `Stream::type`, leaving `offset` at zero.
The positional initializer in `023a00c` crashes during mission loading.

### DirectSound 3D and SDK synchronization

The bundled SDK keeps its base revision in `sdk/REVISION`. The DirectSound
fix is also integrated on the SDK's `xber-cross` branch. When updating the
snapshot, check that the selected revision includes both
`cross/runtime/xdk/dsound.cpp` and `cross/runtime/audio/dsound_spatial.h`
with 3D output routing and deferred updates.

Crimson Sea sends mono voices to 3D mix-in buffers. The mixer applies the
output buffer's spatial settings to its inputs. The game updates these
settings with deferred calls, so the listener and voices must become
audible together at `CommitDeferredSettings`. Run the standalone spatial
tests from the port root.

```bash
mkdir -p build
clang++ -std=c++20 -Isdk/cross/runtime tests/dsound_spatial.cpp -o build/test-spatial
build/test-spatial
```

For a mixer check, set `XBE_AUDIO_CAPTURE` to an empty private directory
and replay movement in the first mission. In `events.csv`, check mono voices
with a nonzero output handle. Crimson Sea sets position and attenuation on
the 3D mix-in buffer. Its inputs should have changing left/right gains
(`g00`, `g01`) as the listener moves. Compare the sum of the captured voice
samples multiplied by their gain matrices with `premix.f32` for complete
pulls. The capture format is interleaved stereo float32 at 48 kHz.
