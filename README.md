<div align="center">

# Biota

**Ecosystem simulation for games.**<br>
Terrain, water, weather, plants and wildlife in a C++17 library that steps one day at a time and never takes over your game loop.

[![Version](https://img.shields.io/github/v/tag/heysuffix/biota?label=version&color=2f7d6d)](CHANGELOG.md)
[![License: MIT](https://img.shields.io/badge/license-MIT-2f7d6d.svg)](LICENSE)
![C++17](https://img.shields.io/badge/C%2B%2B-17-3a5f8f.svg?logo=cplusplus&logoColor=white)
![CMake](https://img.shields.io/badge/CMake-3.16%2B-3a5f8f.svg?logo=cmake&logoColor=white)
![Platforms](https://img.shields.io/badge/platforms-Linux%20%7C%20Windows%20%7C%20macOS%20%7C%20Web-555.svg)

[![Unity](https://img.shields.io/badge/Unity-1f2d33?logo=unity&logoColor=white)](docs/engines.md#unity)
[![Unreal Engine 5](https://img.shields.io/badge/Unreal%20Engine%205-1f2d33?logo=unrealengine&logoColor=white)](docs/engines.md#unreal-engine-5)
[![Godot 4](https://img.shields.io/badge/Godot%204-1f2d33?logo=godotengine&logoColor=white)](docs/engines.md#godot-4-net)
[![WebAssembly](https://img.shields.io/badge/WebAssembly-1f2d33?logo=webassembly&logoColor=white)](docs/engines.md#landscape-in-a-browser)
[![.NET](https://img.shields.io/badge/.NET-1f2d33?logo=dotnet&logoColor=white)](integrations/dotnet)
[![Python](https://img.shields.io/badge/Python-1f2d33?logo=python&logoColor=white)](tools)

[Quick start](#quick-start) · [Models](#pick-a-model) · [Engines](#engines-and-hosts) · [Docs](#documentation) · [Support](#support)

<br>

[![A seeded Biota watershed: rain, fire and wildlife over 90 simulated days](media/biota-demo.gif)](media/biota-ecosystem-demo.mp4)

<sub>A 2,322-cell watershed over 90 days. A rain front crosses the basin, three cells catch fire, herds move. <a href="media/biota-ecosystem-demo.mp4">Full-quality video.</a></sub>

</div>

<br>

## Why Biota

Most games fake their ecology with timers and spawn tables. Biota keeps real stocks instead. Water falls as rain, soaks into soil, runs downhill and evaporates. Plants compete for that water across four canopy layers. Grazers eat the plants, predators eat the grazers, and whatever dies returns to the soil. A drought in one valley shows up a season later as fewer deer.

Your game decides when a day passes and what the player sees. Biota only owns the ecological state.

- **Deterministic.** Same seed, same build, same result. The demo above restores day 48, continues on one thread instead of four, and ends on a byte-identical checkpoint.
- **Conserved.** Water, carbon and nitrogen are integer stocks. Nothing appears or vanishes between ticks unless you add or remove it.
- **Scales out.** Page distant terrain, fauna and watersheds to disk and keep a bounded working set around the player.
- **Embeddable.** A plain C ABI with bindings and adapters for .NET, Unity, Unreal, Godot, Python and WebAssembly.

## Quick start

You need CMake 3.16+, a C/C++17 compiler and Python 3.9+ for the integration tests.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix install
```

A small meadow with a dozen deer, run for one season:

```cpp
#include <eco/world.hpp>
#include <iostream>

int main() {
    eco::Config config;
    config.width = 32;
    config.height = 32;
    config.seed = 17;
    eco::World world(config);

    const auto grass = world.add_plant_species(eco::PlantSpecies{});
    const auto deer = world.add_animal_species(eco::AnimalSpecies{});

    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            world.plant({x, y}, grass, 0.5);
    for (int i = 0; i < 12; ++i)
        world.spawn({4 + 2 * i, 16}, deer);

    for (int day = 0; day < 90; ++day)
        world.step();

    const auto stats = world.statistics();
    std::cout << "day " << stats.day << ": " << world.animals().size()
              << " deer, plant biomass " << stats.biomass << '\n';
}
```

Link it from your own CMake project:

```cmake
find_package(Eco CONFIG REQUIRED)
target_link_libraries(my_game PRIVATE Eco::eco)
```

Point `CMAKE_PREFIX_PATH` at the install directory, or pull the repository in with `add_subdirectory` and link the same target. The CMake package, headers and C++ namespace all use the short name `eco`.

## Pick a model

Biota ships four models. Start with the smallest one that covers your game; they share the same core and you can move up later.

| Model | Good for | Tracks |
| :-- | :-- | :-- |
| **`World`** | A single map with biomes, species and events | Four vegetation layers, hydrology, plant and animal populations, fire, disease, migration routes |
| **`Landscape`** | Terrain and vegetation with exact integer accounting | Weather regions, soil, groundwater, runoff, plant cohorts, seed dispersal, fire history |
| **`Ecosystem`** | Wildlife and water living on a `Landscape` | Individual animals with genetics, reproduction, predation, disease, linked lakes and rivers |
| **`CoupledAtlas`** | Large connected worlds | Chunked, disk-paged terrain, fauna and water with an optional cohort mode for distant herds |

A farming sim might only need `World`. A colony game with regional droughts fits `Landscape`. An open world with herds crossing streamed terrain is what `CoupledAtlas` is for.

## Engines and hosts

| Host | What you get |
| :-- | :-- |
| C / C++ | Link `Eco::eco`, or use the C ABI in `eco/native.h`, `eco/land_native.h` and `eco/system_native.h` |
| .NET | P/Invoke bindings in [`integrations/dotnet`](integrations/dotnet) |
| Python | ctypes clients and command-line tools in [`tools/`](tools) |
| WebAssembly | Landscape runtime in a web worker, [`integrations/web`](integrations/web) |
| Godot 4 | C# adapters, or a Landscape GDExtension |
| Unity | C# components and a checkpoint importer, as source |
| Unreal Engine 5 | Plugin with Blueprint components, as source |

Stage the engine packages from an install:

```sh
python3 tools/stage_engines.py install engine-packages --platform Linux   # or Win64, Mac
```

Setup for each engine, loader paths and packaging notes are in the [engine guide](docs/engines.md).

### Run Landscape in a browser

With an activated Emscripten SDK:

```sh
emcmake cmake -S integrations/web -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
python3 -m http.server 8000 --directory build-web
```

Open `localhost:8000` and load a `.eco` checkpoint (see below).

## Scenarios

Worlds can be authored as JSON instead of code. The files in [`examples/`](examples) show the schema.

```sh
# Compile a scenario, run it for 12 days, save the result
python3 tools/eco_scenario.py examples/landscape.json landscape.eco
python3 tools/eco_host.py install/lib/libeco_native.so landscape.eco --days 12 --output day12.eco

# A coupled world with animals and water bodies
python3 tools/eco_system_scenario.py install/lib/libeco_native.so examples/coupled.json coupled.eco
```

Pass `--scratch <dir>` to the coupled tool to write a paged Atlas catalog instead of a single checkpoint.

## Good to know

- **You own the clock.** Call `step()` from your own timer. Read state between steps, and keep each simulation instance on one thread.
- **Saves are versioned.** `World`, `Landscape`, coupled checkpoints and Atlas catalogs each have their own format and loader. Keep the original file around when migrating between versions.
- **Determinism has limits.** Replays are exact on the same build. Floating-point and compiler differences mean you should test before relying on it for cross-platform lockstep.
- **Tuned for play.** Units are model units, not liters or kilograms. The defaults aim for believable behavior; adjust them for the feel you want.
- **Approximations are opt-in.** Cohort grouping and reused movement only kick in when you enable them, and each has an audit that falls back to the exact model.

## Documentation

| | |
| :-- | :-- |
| [Ecology](docs/ecology.md) | How plants, soil, weather, water and animals interact |
| [Landscape](docs/landscape.md) | Terrain, seasons, vegetation and the integer resource model |
| [Ecosystem](docs/ecosystem.md) | Fauna, watersheds, streaming, paging and cohorts |
| [Host integration](docs/integration.md) | Driving the simulation from a game loop |
| [Engines](docs/engines.md) | Unity, Unreal, Godot, .NET and the browser |

## Contributing

Bug reports, questions and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) for how to build, test and send changes.

## Support

If you're using Biota or thinking about it, I'd like to hear about it: which engine, what kind of world, and where you got stuck. Contact links are on [heysuffix.github.io](https://heysuffix.github.io/).

If Biota saves you time, you can support its development on [Patreon](https://www.patreon.com/cw/heysuffix).

## License

[MIT](LICENSE) © Suffix
