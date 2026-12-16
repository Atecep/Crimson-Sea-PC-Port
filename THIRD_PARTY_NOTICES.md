# Third-party notices

These notices cover the components identified below. They do not grant rights to the original *Crimson Sea* game, its assets or trademarks. The port's own contributions are licensed under the MIT license (see [LICENSE](LICENSE)). Third-party components retain their respective licenses.

## Recompilation and runtime

- **XboxXBERecomp** by TGP482, MIT. See the [SDK license](sdk/LICENSE), [runtime license](sdk/cross/LICENSE) and [XBER-Cross provenance](sdk/cross/IMPORT.md). XboxXBERecomp credits [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) for its overridable function layout and instruction hooks.
- **50 Cent: Bulletproof PC Port contributors** provided the basis for parts of the Vulkan runtime, build scripts and packaging tools. See the [MIT notice](sdk/cross/LICENSE.BULLETPROOF).
- **SDL3**, **Dear ImGui**, **toml++**, **Zydis** and **Zycore** support input, the interface, configuration and translation. See the [SDK notices](sdk/THIRD_PARTY.txt), [runtime notices](sdk/cross/THIRD_PARTY.txt) and the component licenses in each package's `LICENSES/` directory.
- **LLVM, Clang and LLD** support local code generation and linking. See the [LLVM license](sdk/tools/LLVM-LICENSE.txt) and the platform notices distributed with the tools.

## Graphics and typography

- **SMAA** by Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro and Diego Gutierrez. The [shader and lookup tables](sdk/cross/runtime/gpu/smaa/) carry the original MIT notices.
- **FidelityFX Contrast Adaptive Sharpening** by AMD. The [CAS headers](sdk/cross/runtime/gpu/cas/) carry the notices reproduced below.
- **DejaVu Sans Bold** supplies a subset of glyphs for keyboard labels. See the [font license and credits](icons/kbm/key-labels-LICENSE.txt) for Bitstream Vera, DejaVu and Arev.

## Platform packages

The Linux package includes notices for glslang, SPIRV-Tools, SPIRV-Headers and bundled runtime libraries. The corresponding GNU runtime source archive is a separate release asset.

The Windows package includes notices for DirectX Shader Compiler, Vulkan-Headers and Vulkan-Loader. The Windows build records the Visual C++ runtime versions and redistribution reference in `LICENSES/BUILD-INPUTS.txt`.

[RecompLauncher](https://recomplauncher.com/) is an optional application distributed separately. The port provides its own launcher manifest.

## AMD FidelityFX CAS notice

```text
Copyright (c) 2017-2019 Advanced Micro Devices, Inc. All rights reserved.
Copyright (c) <2014> <Michal Drobot>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```
