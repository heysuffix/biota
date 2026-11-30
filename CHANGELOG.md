# Changelog

## 0.3.0

First public release.

- `World`: single-map simulation with biomes, four vegetation layers, hydrology, food webs, fire, disease and migration.
- `Landscape`: terrain, weather, soil and water with integer resource accounting and versioned checkpoints.
- `Ecosystem`: individual animals with genetics, predation and disease, linked to lakes and rivers.
- `CoupledAtlas`: chunked, disk-paged worlds with optional cohort mode for distant populations.
- C ABI with .NET and Python bindings.
- Source adapters for Unity, Unreal Engine 5 and Godot 4, plus a WebAssembly Landscape runtime.
- JSON scenario compiler and command-line host tools.
