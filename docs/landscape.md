# Deterministic landscape API

The optional `eco::landscape::Landscape` model is included in the C++ library. Existing `eco::World` and its native ABI retain their behavior and save format. Landscape is a distinct model, with a distinct checkpoint and no implicit conversion. The C interface is declared in `eco/land_native.h`. See [engine integrations](engines.md) for available adapters.

## Example

```cpp
#include <eco/landscape.hpp>
using namespace eco::landscape;
Landscape world;
Species grass;
grass.id = 1;
world.register_species(grass);
Cell soil;
soil.surface = 1000;
soil.mineral_n = 500;
soil.cohorts.push_back({1, 200, 20});
world.insert({0, 0}, soil);
world.step(4);
auto restored = Landscape::load(world.save());
```

Link `Eco::eco` as before. The library uses C++17 standard threads.

## Simulation contract

Coordinates are signed 32-bit integers; only explicitly inserted cells participate. Missing neighbors are sealed. The registry supports 64 species, a cell up to 32 species cohorts and 64 seed banks, and a landscape up to 65,536 cells. A cohort is a species aggregate within a cell, not a collection of individual plants. Layer numbers range from 0 (ground) through 3 (canopy).

Water, carbon and nitrogen are nonnegative integer model units; rates are per thousand, temperature is in tenths of a degree Celsius and elevation in meters. Parameters are tuned for games, not calibrated against field data. Rain, evaporation, photosynthetic carbon assimilation, litter respiration, combustion, emitted nitrogen, runoff overflow and transpiration are explicitly accounted. Internal transfers include snowmelt, infiltration, groundwater equalization, mineralization, runoff nitrogen and reproductive allocation. Commands are external transfers; the daily ledger covers step only. The last ledger is transient.

The order of a tick is forcing, hydrological transfer, vegetation and soil processes, then seed reconciliation. Cell processing uses prior-day canopy and infection state. Competing cohorts receive proportional water and nitrogen budgets; integer remainder ties are resolved by species ID. Unused allocations remain in their soil pools. Germination transfers seed stocks rather than creating plant biomass. The full step is committed only after validation and exact global accounting. Invalid commands are rejected as an entire ordered batch. Harvest removes carbon and its proportional nitrogen from the simulation.

The scheduler partitions independent cells into workers and reconciles outgoing flows in canonical coordinate order. The caller must not concurrently mutate or inspect the same landscape. A stock safety cap can reject a whole tick rather than discard resources. Checkpoints are canonical text, bounded and validated; the digest is a non-cryptographic replay fingerprint, not an authentication mechanism.

This version uses sparse ordered maps and copies tick state. It is not a chunk-streaming or adaptive-resolution implementation. Rainfall is a keyed, seasonally modulated spatial field interpolated over a 16-cell lattice, rather than an atmospheric advection simulation. Groundwater is a simplified equalization model. Plant infections represent species-specific susceptibility to a generic pressure model, not a strain registry. The separate opt-in Ecosystem API now couples Landscape with individual fauna and aquatic reservoirs. Weather regions, wind-biased seed transport, flood routing, fire history and thermal acclimation extend the Landscape model. Landscape checkpoints read versions 1–4; old-format loading does not imply identical trajectories to older algorithms. See [ecosystem](ecosystem.md) for the integration and storage boundaries.
