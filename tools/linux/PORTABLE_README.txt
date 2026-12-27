Crimson Sea – PC Port v0.8.2
Native Vulkan PC Port for Windows and Linux
Linux x86-64 portable package

1. Extract the complete archive to a writable directory.
2. Place your original Xbox Crimson Sea ISO in assets/. Any name ending in
   .iso works. This build accepts the same game revision as its developer build.
3. Open CrimsonSea. The first launch prepares the game code offline, then
   starts the game. Later launches reuse userdata/guest/guest.so.

Use Esc or close the preparation window to cancel. Open CrimsonSea again
to retry. Diagnostics are in userdata/logs/. Keep userdata/ with the package
when moving it if you want to retain the generated code, settings and saves.

When upgrading from v0.8.0 or v0.8.1, keep assets/ and userdata/ and extract the
complete new package. The first launch rebuilds the cached game code
automatically. Saves and settings are preserved.

Requires an x86-64-v2 processor, glibc 2.35 or newer, and a Linux desktop
session with the system C++ runtime, zlib, Vulkan loader and a working driver.
The Ubuntu 22.04 (Jammy) build environment defines the library baseline.
See LICENSES/PROVENANCE.txt and LICENSES/ELF-REQUIREMENTS.tsv for the package
inputs and required symbol versions.
