# Host integration

The host owns the simulation clock, rendering, physics, input and asset mapping. Eco owns the ecological state. Create a world with a fixed seed, register plant and animal definitions, and initialize cells. Use the returned identifiers to map game assets to simulation species.

```cpp
#include <eco/clock.hpp>
eco::World world;
eco::Clock clock(0.5);
auto grass = world.add_plant_species({});
world.plant({3, 4}, grass);
clock.advance(world, 1.0, [](const eco::World& state) {
    // Consume events before advancing to the next day.
    for (const auto& event : state.events()) {
        (void)event;
    }
});
```

Use a single owning thread. Copy state into rendering buffers when needed; borrowed references are not stable across mutation. The fixed-step clock retains excess elapsed time when its per-call limit is reached. Persist its pending time separately if needed. Save files include the seed stream and next animal identity; transient events are not persisted. Loading produces a separate world and rejects invalid input.

## Units and model limits

A tick represents one day. Elevation is in meters, temperature in degrees Celsius, and resources are normalized. The grid uses four-connected movement with Manhattan distance queries. Terrain elevation drives downhill runoff; the season drives weather and temperature. Biomes control local climate, fertility, movement and fire susceptibility. Plant competition occurs within four strata, with canopy shading and shared soil resources. Each stratum has one dominant stand per cell. Feeding rules can override default diet interactions. Animal decisions are local and processed in stable identity order; this is a deliberate approximation, with possible ordering bias. Population is bounded by configuration and available resources. Bitwise reproducibility across platforms is not guaranteed, and parameters are tuned for games rather than field data.

## Packaging

```sh
cmake --install build --prefix install
```

A consuming CMake project can use `find_package(Eco CONFIG REQUIRED)` and link `Eco::eco`. Set `CMAKE_PREFIX_PATH` to the install directory. The public headers contain no engine-specific types.

## World commands and snapshots

Use `set_weather` to apply a global climate modifier until replaced or reset with `Weather{}`. Combine it with regional biomes to model drought or a wet period. Use `harvest`, `remove_animal`, `ignite` and `extinguish` to apply gameplay disturbances. A `Snapshot` owns a copy of the grid, animals and transient events for transfer to rendering systems; the host must still take the copy on the owning thread. Snapshots are presentation data, not a replacement for the versioned save format.

Species and biome definitions can be queried by their registered IDs. `animal(id)` returns a borrowed pointer or null when the animal no longer exists. Snapshot cells are row-major; use its width and height to map them to world coordinates.
