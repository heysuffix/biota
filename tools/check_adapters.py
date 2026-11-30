#!/usr/bin/env python3
"""Verify the public adapter declarations against the C ABI."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]

def source(path):
    return (ROOT / path).read_text(encoding="utf-8")

def declarations(text, pattern):
    result = {}
    for match in re.finditer(pattern, text, re.M):
        name, args = match.groups()
        if name in result:
            raise ValueError(f"duplicate declaration: {name}")
        result[name] = [] if args.strip() in ("", "void") else [x.strip() for x in args.split(",")]
    return result

STRUCTS = {
    "eco_config_desc": "Configuration", "eco_biome_desc": "BiomeDefinition",
    "eco_hydrology_view": "Hydrology", "eco_stand_view": "Stand",
    "eco_region_view": "RegionStatistics", "eco_cell_view": "Cell",
    "eco_animal_view": "Animal", "eco_plant_desc": "PlantDefinition",
    "eco_animal_desc": "AnimalDefinition", "eco_event_view": "Event",
}
TYPES = {"int32_t": "int", "uint32_t": "uint", "uint64_t": "ulong",
         "double": "double", "Stratum": "uint", "Diet": "uint"}

def layout(body):
    result = []
    for field in body.split(";"):
        if not field.strip():
            continue
        match = re.fullmatch(r"(?:public\s+)?(\w+)\s+(.+)", field.strip(), re.S)
        if not match:
            raise ValueError(f"unknown field declaration: {field}")
        kind, names = match.groups()
        for name in names.split(","):
            array = re.search(r"\[(\d+)\]", name)
            result.extend([TYPES.get(kind, kind)] * (int(array[1]) if array else 1))
    return result

def check_types(header, managed, api, bridge):
    for native, cs in STRUCTS.items():
        a = re.search(r"typedef struct " + native + r"\s*\{([^}]+)\}", header)
        b = re.search(r"public struct " + cs + r"\s*\{([^}]+)\}", managed)
        if not a or not b or layout(a[1]) != layout(b[1]):
            raise ValueError(f"interop field layout mismatch: {native} / {cs}")
    for name, args in api.items():
        for a, b in zip(args, bridge[name]):
            native = re.match(r"(?:eco_\w+|uint64_t|uint32_t|int32_t|double|char|void)\s*\**",
                              re.sub(r"\bconst\s+", "", a))[0].replace(" ", "")
            cs = re.match(r"(?:(?:out|ref)\s+)?\w+(?:\[\])?",
                          re.sub(r"^\[(?:In|Out)\]\s*", "", b))[0]
            if native == "eco_world*":
                allowed = ("World", "IntPtr")
            elif native == "eco_world**":
                allowed = ("out IntPtr",)
            elif native == "char*":
                allowed = ("IntPtr", "byte[]")
            elif native.endswith("*"):
                base = native[:-1]
                mapped = STRUCTS.get(base, TYPES.get(base, base))
                allowed = ("out " + mapped, "ref " + mapped, mapped + "[]")
            else:
                allowed = (TYPES.get(native, native),)
                cs = TYPES.get(cs, cs)
            if cs not in allowed:
                raise ValueError(f"interop type mismatch: {name}: {a} / {b}")
    returns = dict((name, kind.strip()) for kind, name in re.findall(
        r"ECO_API\s+([\w\s*]+?)\s+(eco_\w+)\(", header))
    managed_returns = dict((name, kind) for kind, name in re.findall(
        r"extern\s+(\w+)\s+(eco_\w+)\(", managed))
    for name, kind in returns.items():
        mapped = "IntPtr" if kind == "const char*" else TYPES.get(kind, kind)
        if managed_returns.get(name) != mapped:
            raise ValueError(f"interop return mismatch: {name}")

def check_additional():
    # Check every exported symbol, including two managed overloads for save.
    for stem, managed_name in (("land", "EcoLandscape"), ("system", "EcoCoupled")):
        header = source("include/eco/"+stem+"_native.h")
        implementation = source("src/"+stem+"_native.cpp")
        managed = source("integrations/dotnet/"+managed_name+".cs")
        prefix = "eco_land_" if stem == "land" else "eco_sim_"
        api = declarations(header, r"ECO_API\s+[\w\s*]+?\b("+prefix+r"\w+)\(([^)]*)\);")
        native = declarations(implementation, r"^(?:uint32_t|int32_t|void|const char\*)\s+("+prefix+r"\w+)\(([^)]*)\)\s*\{")
        if {k:len(v) for k,v in api.items()} != {k:len(v) for k,v in native.items()}:
            raise ValueError(stem+": native ABI declaration/definition mismatch")
        imports = re.findall(r"\[DllImport\(([^\]]+)\)\]\s+[^;]*?\bextern\s+\w+\s+(\w+)\((.*)\);",
                             managed)
        symbols = set()
        for attributes, name, args in imports:
            alias = re.search(r'\bEntryPoint\s*=\s*"(\w+)"', attributes)
            symbol = alias[1] if alias else name
            if symbol not in api:
                raise ValueError(f"{stem}: unknown managed native declaration {name} -> {symbol}")
            if (len(args.split(",")) if args.strip() else 0) != len(api[symbol]):
                raise ValueError(f"{stem}: managed native arity mismatch for {name}")
            symbols.add(symbol)
        if stem == "system" and symbols != api.keys():
            raise ValueError("coupled managed ABI missing: "+str(api.keys()-symbols))
        for key in ("abi","error","destroy","step","get_info","save","load","replay"):
            if prefix+key not in symbols:
                raise ValueError(stem+": required managed symbol missing "+key)
    root = "integrations/unreal/Eco/Source/EcoRuntime/"
    for name in ("Landscape", "Coupled"):
        header = source(root+"Public/Eco"+name+"Component.h")
        implementation = source(root+"Private/Eco"+name+"Component.cpp")
        declared = declarations(header, r"UFUNCTION\([^)]*\)\s+\w+\s+(\w+)\(([^)]*)\)\s*(?:const)?;")
        defined = declarations(implementation, r"^\w+\s+UEco"+name+r"Component::(\w+)\(([^)]*)\)")
        for symbol, args in declared.items():
            if symbol not in defined or len(args) != len(defined[symbol]):
                raise ValueError(name+": Blueprint mismatch "+symbol)


def check():
    header = source("include/eco/native.h")
    native = source("src/native.cpp")
    managed = source("integrations/dotnet/EcoWorld.cs")
    root = "integrations/unreal/Eco/Source/EcoRuntime/"
    unreal_h = source(root + "Public/EcoWorldComponent.h")
    unreal_c = source(root + "Private/EcoWorldComponent.cpp")
    api = declarations(header, r"ECO_API\s+[\w\s*]+?\b(eco_\w+)\(([^)]*)\);")
    impl = declarations(native, r"^(?:uint32_t|int32_t|void|const char\*)\s+(eco_\w+)\(([^)]*)\)\s*\{")
    bridge = declarations(managed, r"extern\s+\w+\s+(eco_\w+)\(([^)]*)\);")
    def arity(mapping):
        return {name: len(args) for name, args in mapping.items()}
    if arity(api) != arity(impl) or arity(api) != arity(bridge):
        raise ValueError("native declaration/implementation/managed arity mismatch")
    check_types(header, managed, api, bridge)
    check_additional()

    blueprint = declarations(unreal_h, r"UFUNCTION\([^)]*\)\s+\w+\s+(\w+)\(([^)]*)\);")
    definitions = declarations(unreal_c, r"^\w+\s+UEcoWorldComponent::(\w+)\(([^)]*)\)")
    for name, args in blueprint.items():
        if definitions.get(name) is None or len(definitions[name]) != len(args):
            raise ValueError(f"Blueprint declaration mismatch: {name}")
    calls = set(re.findall(r"\b(eco_\w+)\(", unreal_c))
    if not calls <= api.keys():
        raise ValueError(f"unknown Unreal native calls: {calls - api.keys()}")
    for engine in ("unity", "godot"):
        text = source(f"integrations/{engine}/Ecosystem.cs")
        for symbol in ("World.Create", "Simulation.Step", "Simulation?.Dispose"):
            if symbol not in text:
                raise ValueError(f"{engine}: missing {symbol}")
    print(f"{len(api)} native and managed declarations; {len(STRUCTS)} data layouts; "
          f"{len(blueprint)} Blueprint declarations; source checks passed")

if __name__ == "__main__":
    try:
        check()
    except (ValueError, OSError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
