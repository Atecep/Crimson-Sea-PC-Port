#!/usr/bin/env python3
"""Regenerate and verify the XBER-Cross metadata against the local retail XBE."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tomllib

ROOT = Path(__file__).resolve().parents[1]
METADATA = ROOT / "xdk/5120"
EXPECTED_SHA256 = "e3d908bc6042681325e7f694866ea992f9568f67a3252896d2b7970323185613"


def read_toml(path):
    with path.open("rb") as stream:
        return tomllib.load(stream)


def run(tool, *args):
    subprocess.run([tool, *args], cwd=ROOT, check=True)


def validate(tools):
    image = ROOT / "assets/default.xbe"
    if hashlib.sha256(image.read_bytes()).hexdigest() != EXPECTED_SHA256:
        raise ValueError(f"{image}: expected SHA-256 {EXPECTED_SHA256}")
    seeds = METADATA / "crimson-sea.toml"
    expected = read_toml(seeds)
    scratch = ROOT / "build/metadata"
    metadata = scratch / "metadata-5120"
    local_build = metadata / "5120"
    local_build.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(METADATA / "layout.toml", local_build / "layout.toml")

    seed_config = scratch / "sign-input.toml"
    seed_config.write_text(
        seeds.read_text(encoding="utf-8").replace('"assets/default.xbe"', json.dumps(image.as_posix(), ensure_ascii=False)),
        encoding="utf-8",
    )
    scanner = tools / "xbe_symbols"
    signatures = local_build / "signatures.toml"
    run(scanner, "--sign", seed_config, "--out", signatures)
    signed = read_toml(signatures)
    for name in expected["symbols"]:
        signature = signed["symbols"][name]
        if not signature.get("len") or signature.get("count", 1) != 1:
            raise ValueError(f"{name}: signature is empty or requires link-order disambiguation")

    scan = scratch / "game.scanned.toml"
    run(scanner, "assets/default.xbe", metadata, "--out", scan, "--name", "game")
    recognized = read_toml(scan)
    for table in ("symbols", "data"):
        for name, address in expected[table].items():
            if recognized[table].get(name) != address:
                raise ValueError(f"{name}: scanner disagrees with the verified address {address:#x}")

    # The scanner propagates reviewed ABI locations from signed functions.
    scanned_abi = recognized.get("abi", {})
    for name, locations in scanned_abi.items():
        if expected["abi"].get(name) != locations:
            raise ValueError(f"{name}: scanner ABI differs from the reviewed mapping")
    abi = "".join(
        f'{name} = [{", ".join(f"{location!r}" for location in locations)}]\n'
        for name, locations in expected["abi"].items() if name not in scanned_abi
    )
    config = scratch / "game.toml"
    scanner_output = scan.read_text(encoding="utf-8")
    extra_funcs = expected.get("functions", {})
    if extra_funcs:
        func_rows = "".join(f'"{addr}" = {name!r}\n' for addr, name in extra_funcs.items())
        scanner_output = scanner_output.replace("[functions]\n", "[functions]\n" + func_rows, 1)
    for table in ("symbols", "data"):
        local = expected.get(f"local_{table}", {})
        overlap = local.keys() & recognized[table].keys()
        if overlap:
            raise ValueError(f"{table}: scanner and manual bindings overlap: {sorted(overlap)}")
        rows = "".join(f"{name} = {address:#x}\n" for name, address in local.items())
        heading = f"[{table}]\n"
        scanner_output = scanner_output.replace(heading, heading + rows, 1)
    if "[abi]\n" in scanner_output:
        scanner_output = scanner_output.replace("[abi]\n", "[abi]\n" + abi, 1)
    else:
        scanner_output += "\n[abi]\n" + abi
    combined = tomllib.loads(scanner_output)
    if combined["abi"] != expected["abi"]:
        raise ValueError("Final ABI mappings differ from the reviewed mappings")
    config.write_text(scanner_output, encoding="utf-8")
    run(tools / "xbe_recomp", config, "--xdk", metadata, "--image-symbols-only", scratch / "bindings")
    private = METADATA / "signatures.toml"
    if not private.exists():
        shutil.copyfile(signatures, private)
    elif private.read_bytes() != signatures.read_bytes():
        # Signatures from the previous SDK omit the optional ABI locations.
        existing = read_toml(private)
        for name, signature in signed["symbols"].items():
            if "abi" in signature and "abi" not in existing["symbols"].get(name, {}):
                if signature["abi"] == expected["abi"].get(name):
                    del signature["abi"]
        if existing != signed:
            raise ValueError(f"{private} differs from regenerated signatures. Existing file preserved.")
    print(f"Verified {len(expected['symbols'])} functions and {len(expected['data'])} data references.")
    print(f"Verified configuration: {config}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tools", type=Path, default=ROOT / "build/native")
    args = parser.parse_args()
    try:
        validate(args.tools.resolve())
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")
