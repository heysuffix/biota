#!/usr/bin/env python3
"""Stage source adapters and a native library from a CMake installation."""
import argparse
from pathlib import Path
import shutil
import sys

PLATFORMS = {
    "Win64": ("eco_native.dll", "eco_native.lib"),
    "Linux": ("libeco_native.so",),
    "Mac": ("libeco_native.dylib",),
}

def find_unique(root, name):
    matches = [p for p in root.rglob(name) if p.is_file()]
    if len(matches) != 1:
        raise ValueError(f"expected one {name} in {root}; found {len(matches)}")
    return matches[0]

def stage(prefix, output, platform):
    adapters = find_unique(prefix, "EcoWorld.cs").parent.parent
    native = [find_unique(prefix, name) for name in PLATFORMS[platform]]
    headers = [find_unique(prefix, name) for name in ("native.h", "land_native.h", "system_native.h")]
    if output.exists():
        raise ValueError(f"destination already exists: {output}")
    output.mkdir(parents=True)
    try:
        unity = output / "Unity" / "Assets"
        scripts = unity / "Scripts" / "Eco"
        scripts.mkdir(parents=True)
        shutil.copy2(adapters / "dotnet" / "EcoWorld.cs", scripts)
        shutil.copy2(adapters / "unity" / "Ecosystem.cs", scripts)
        shutil.copy2(adapters / "dotnet" / "EcoLandscape.cs", scripts)
        shutil.copy2(adapters / "dotnet" / "EcoCoupled.cs", scripts)
        shutil.copy2(adapters / "unity" / "CoupledSimulation.cs", scripts)
        shutil.copy2(adapters / "unity" / "LandscapeSimulation.cs", scripts)
        shutil.copy2(adapters / "unity" / "LandscapeCheckpointAsset.cs", scripts)
        shutil.copy2(adapters / "unity" / "EcoAcceptancePlayer.cs", scripts)
        shutil.copytree(adapters / "unity" / "Editor", scripts / "Editor")
        plugins = unity / "Plugins" / platform
        plugins.mkdir(parents=True)
        shutil.copy2(native[0], plugins)

        godot = output / "Godot"
        godot.mkdir()
        shutil.copy2(adapters / "dotnet" / "EcoWorld.cs", godot)
        shutil.copy2(adapters / "godot" / "Ecosystem.cs", godot)
        shutil.copy2(adapters / "dotnet" / "EcoLandscape.cs", godot)
        shutil.copy2(adapters / "dotnet" / "EcoCoupled.cs", godot)
        shutil.copy2(adapters / "godot" / "CoupledSimulation.cs", godot)
        shutil.copy2(adapters / "godot" / "LandscapeSimulation.cs", godot)
        shutil.copy2(native[0], godot)
        shutil.copytree(adapters / "godot" / "native", godot / "NativeSource")

        unreal = output / "Unreal" / "Plugins" / "Eco"
        shutil.copytree(adapters / "unreal" / "Eco", unreal)
        third_party = unreal / "ThirdParty" / "Eco"
        include = third_party / "include" / "eco"
        include.mkdir(parents=True)
        for header in headers:
            shutil.copy2(header, include)
        binaries = third_party / platform
        binaries.mkdir()
        for path in native:
            shutil.copy2(path, binaries)
    except Exception:
        shutil.rmtree(output)
        raise

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("prefix", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--platform", choices=PLATFORMS, required=True)
    args = parser.parse_args()
    stage(args.prefix.resolve(), args.output.resolve(), args.platform)

if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
