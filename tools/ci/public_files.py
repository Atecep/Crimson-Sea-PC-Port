"""Common first-launch inputs. This module has no access to the CI title argument."""
import hashlib
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
ICONS = {name: digest for digest, name in (
    line.split("  ", 1) for line in Path(__file__).with_name("icons.sha256").read_text().splitlines()
)}
FILES = {
    "compiler/include/audio/apu_window.h": "sdk/cross/runtime/audio/apu_window.h",
    "compiler/portable_guest_module.cc": "sdk/cross/runtime/app/portable_guest_module.cc",
    "compiler/include/app/portable_guest_abi.h": "sdk/cross/runtime/app/portable_guest_abi.h",
    "LICENSES/CrimsonSea-MIT.txt": "LICENSE",
    "LICENSES/CrimsonSea-THIRD-PARTY.md": "THIRD_PARTY_NOTICES.md",
    "recomplauncher.json": "recomplauncher.json",
    "compiler/xdk/5120/layout.toml": "xdk/5120/layout.toml",
    "compiler/config/crimson-sea.toml": "xdk/5120/crimson-sea.toml",
    "LICENSES/Cross.txt": "sdk/cross/LICENSE",
    "LICENSES/Cross-ThirdParty.txt": "sdk/cross/THIRD_PARTY.txt",
    "LICENSES/Bulletproof-MIT.txt": "sdk/cross/LICENSE.BULLETPROOF",
    "LICENSES/SDK-REVISION.txt": "sdk/REVISION",
}


def public_files():
    files = {name: (ROOT / source).read_bytes() for name, source in FILES.items()}
    for name, digest in ICONS.items():
        path = ROOT / name
        if not path.resolve().is_relative_to(ROOT / "icons") or path.is_symlink():
            raise ValueError(f"Invalid icon path: {name}")
        files[name] = path.read_bytes()
        if hashlib.sha256(files[name]).hexdigest() != digest:
            raise ValueError(f"Unexpected icon: {name}")

    # The SDK reads [symbols] and [data]. Apply the port's extra bindings
    # after including the public seeds. The user supplies the image at launch.
    seeds = files["compiler/config/crimson-sea.toml"].decode()
    local = seeds[seeds.index("[local_symbols]"):seeds.index("[abi]")]
    files["compiler/config/game.toml"] = (
        'includes = ["crimson-sea.toml"]\n[xbe]\nxdk = 5120\npartitions = 128\n'
        + local.replace("[local_symbols]", "[symbols]").replace("[local_data]", "[data]")
    ).encode()
    return files


if __name__ == "__main__":
    stage = Path(sys.argv[1])
    stage.mkdir()
    for name, data in public_files().items():
        path = stage / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        print(name)
