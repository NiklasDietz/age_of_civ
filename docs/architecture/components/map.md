# Component: map

## Responsibility

Stores the hex tile grid and provides all geometry, terrain, pathfinding, fog of war, start
placement, and the full procedural map generator -- a plate-tectonics simulation in which
every plate carries its own lattice of crust, read onto the hex grid and refined by
climate/river/lake/resource passes.

## Key files

- [include/aoc/map/HexGrid.hpp](../../../include/aoc/map/HexGrid.hpp) -- `HexGrid`: flat
  SoA arrays indexed by `row * width + col` (odd-r offset coords); one contiguous
  `std::vector` per property. Two topologies: `Flat` and `Cylindrical` (east-west wrap).
  Carries worldgen output layers consumed downstream, including per-tile `plateId` and the
  plate-boundary classification `boundaryTypeTile`
  ([:749](../../../include/aoc/map/HexGrid.hpp#L749), 0 none / 1 convergent / 2 divergent /
  3 transform) that drives margin classification, resource geology, and the renderer's
  plate-boundary overlay.
- [include/aoc/map/HexGridLayers.hpp](../../../include/aoc/map/HexGridLayers.hpp) --
  `HexGrid::visitLayers()`: every container layer of the grid by name; the save format and
  the `.aocmap` cache iterate it instead of naming layers by hand.
- [include/aoc/map/StartPlacement.hpp](../../../include/aoc/map/StartPlacement.hpp) --
  `chooseStartPositions(grid, playerCount, rng)`: the start-position picker shared by the
  graphical game (`src/app/Application.cpp:2177`) and the headless simulator
  (`src/tools/HeadlessSimulation.cpp:455`).
- [include/aoc/map/HexCoord.hpp](../../../include/aoc/map/HexCoord.hpp) -- offset/axial
  conversion, neighbor enumeration, distance, rings.
- [include/aoc/map/Terrain.hpp](../../../include/aoc/map/Terrain.hpp) -- `TerrainType`
  enum and per-terrain yield tables.
- [include/aoc/map/MapGenerator.hpp](../../../include/aoc/map/MapGenerator.hpp) --
  `MapGenerator`: top-level entry point. `Config` holds width/height/seed/`MapType`
  (only `Continents` is live)/`MapSize`/topology/projection/`tectonicTotalMy`/
  `seaLevelDelta`/`climatePhase`/`ResourcePlacementMode` (Realistic, Fair, Random). Sea
  level is not a config ratio -- it is solved physically (below).
- [include/aoc/map/LandmassMetrics.hpp:33](../../../include/aoc/map/LandmassMetrics.hpp#L33)
  -- `computeLandmassSizes()`: per-tile connected-land-component sizes used by start
  placement to keep capitals off sub-settleable islets.
- [include/aoc/map/Pathfinding.hpp](../../../include/aoc/map/Pathfinding.hpp) -- A\* over
  the hex grid (reads `GameState` for ownership, hence the `map → game` include edge).
- [include/aoc/map/FogOfWar.hpp](../../../include/aoc/map/FogOfWar.hpp) -- per-player
  visibility/explored bitsets.
- [include/aoc/map/RiverGameplay.hpp](../../../include/aoc/map/RiverGameplay.hpp) --
  river adjacency combat effects.

### Tectonic core (plates on moving lattices)

The planet is simulated by `aoc::map::gen::tectonics`
([include/aoc/map/gen/tectonics/Tectonics.hpp](../../../include/aoc/map/gen/tectonics/Tectonics.hpp)).
Every plate is a rigid body with a rotation and an angular velocity, and carries its crust on
a cube-sphere lattice (`SphereGrid`,
[include/aoc/map/gen/tectonics/SphereGrid.hpp](../../../include/aoc/map/gen/tectonics/SphereGrid.hpp))
fixed in the plate's own frame, so crust is never resampled while the plate drifts. One
`Crust` cell ([include/aoc/map/gen/tectonics/Crust.hpp](../../../include/aoc/map/gen/tectonics/Crust.hpp))
holds thickness, birth time, sediment, a volcanic edifice and the times of its last orogeny,
arc volcanism, rifting and plume; elevation follows from thickness and sea floor age
(`crustElevationM`). The cell also keeps the record that the mineral pass reads: its total
time as a volcanic arc, the thickness of other continents stacked on it in collisions, and
the place on the globe where its sediment settled. The crust carries that record with it
as its plate moves. The whole world is a `TectonicState`
([include/aoc/map/gen/tectonics/TectonicState.hpp](../../../include/aoc/map/gen/tectonics/TectonicState.hpp)).

One step (`stepTectonics`,
[src/map/gen/tectonics/Tectonics.cpp](../../../src/map/gen/tectonics/Tectonics.cpp)) runs, in
order: plate motion (`movePlates`); the phase of the supercontinent cycle (gather, break up,
disperse); overlaps between plates, where the denser side subducts or two continents collide
(`resolveContacts`); new sea floor and stretched margins in the gaps (`fillGaps`); mantle
plumes (`applyPlumes`); sea level, set so that the configured share of the planet is dry
(`updateSeaLevel`); arcs and Andean thickening (`growArcs`); welding of collided continents
(`resolveCollisions`); erosion down to a river grade, with the sediment carried to drowned
shelves and basins (`erodeAndDeposit`); plate velocities from slab pull and the cycle's mantle
flow (`updateVelocities`); rifting (`riftPlates`). `simulateTectonics` seeds a world
(`seedWorld`), steps it through the configured cycles and returns a `TectonicWorld` snapshot
on the world lattice.

The previous raster simulation (`SphereField`, `SphereFieldPhysics`, `Terrane`,
`WilsonSchedule`, `PostSim`) is still compiled for its two tests, but the generator no longer
calls it.

### Generator pipeline (`src/map/MapGenerator.cpp` + `src/map/gen/`)

`simulateTectonics` (above) → `chooseMapFrame`
([include/aoc/map/gen/tectonics/MapFrame.hpp](../../../include/aoc/map/gen/tectonics/MapFrame.hpp),
draws the spin axis at random, again if it would put more land beyond latitude 70 than Earth's
10.5 %, and turns the map seam to the meridian with least land) → `samplePlanet`
([include/aoc/map/gen/PlanetTiles.hpp](../../../include/aoc/map/gen/PlanetTiles.hpp), sixteen
sub-samples per tile through the map projection, plus coast detail below the lattice's
resolution; it also condenses the crust record into a `TileGeology`,
[include/aoc/map/gen/TileGeology.hpp](../../../include/aoc/map/gen/TileGeology.hpp)) →
`publishPlanet`
([include/aoc/map/gen/PlanetLayers.hpp](../../../include/aoc/map/gen/PlanetLayers.hpp): plates,
`boundaryTypeTile`, active/passive margins, sediment, crust age, hotspots, the globe raster)
→ `Thresholds`
([src/map/gen/Thresholds.cpp:19](../../../src/map/gen/Thresholds.cpp#L19), land/water cut at
solved sea level, shiftable by `seaLevelDelta`) → `Relief` → `ClimateBiome` and the
biome-subtype layers → `Lakes` (endorheic basins) → lake purge (islands of every size are kept) →
features → rivers → resources → chokepoints.

Climate (`ClimateBiome`, with the rain from
[include/aoc/map/gen/Precipitation.hpp](../../../include/aoc/map/gen/Precipitation.hpp)) gives
every land tile a mean annual temperature in Celsius and a precipitation in mm per year, kept in
`TerrainFields::climate`. The rain comes from tracing the air that reaches the tile 4000 km back
along the wind belts (trades, westerlies, polar easterlies) on the globe raster, averaged over
four seasonal positions of the belts: the air fills over the ocean (column water by
Clausius-Clapeyron), rains out over land with Turc-Pike evapotranspiration returning part of it,
loses water on rising ground, dries where its belt sinks and draws in ocean air where it rises.
The biome is the isotherm band plus the aridity index, Holdridge potential evapotranspiration
over precipitation: Desert from 4, Plains from 1.6 or below 2 C, Grassland otherwise.

Rivers (`generateRivers`, [src/map/gen/Rivers.cpp](../../../src/map/gen/Rivers.cpp)) run along
tile sides, over the graph of tile corners
([include/aoc/map/gen/HexCorners.hpp](../../../include/aoc/map/gen/HexCorners.hpp)). Each land
tile's runoff (precipitation minus Turc-Pike evapotranspiration, times the tile's area on the
sphere) is shared among its six corners. `routeDrainage`
([include/aoc/map/gen/Drainage.hpp](../../../include/aoc/map/gen/Drainage.hpp)) floods up from
the corners that touch water or the map edge, lowest level first, so closed hollows fill to their
spill point and flats drain by the shortest way, and sums the water down the routes. A side is a
river where its upper corner carries at least 1000 m3/s from a catchment of at least
200,000 km2, about five tiles. Desert beside a river becomes floodplain. Every corner of a lake
drains to the corner where the flood reached it, and the lake passes on there what reaches it
plus the rain on it less its evaporation (the Holdridge potential), never less than nothing
(`settleLakes`, [include/aoc/map/gen/LakeBalance.hpp](../../../include/aoc/map/gen/LakeBalance.hpp)).
A lake that loses more than reaches it keeps only its lowest tiles, as many as its inflow can
balance, or dries up when that is fewer than four; its dry bed becomes land of its climate's
biome, and the water is routed again with such lakes as sinks.

Minerals come first (`placeMineralDeposits`,
[include/aoc/map/gen/MineralDeposits.hpp](../../../include/aoc/map/gen/MineralDeposits.hpp)).
Every tile gets a strength from 0 to 1 for each `OreSetting`: young arc, old arc, suture,
craton, rifted margin, plume track and basin from the `TileGeology`, the climate under which
the basin's sediment settled from the latitude it had then, and laterite, desert, salt pan,
placer and beach from the surface. Every mineral has a deposit model, a short list of
settings with weights, and a quota of tiles per thousand land tiles; its tiles are drawn
among the free tiles by the model's score. `Resources.cpp` then adds crops and animals by
climate, a backstop that tops up goods the economy cannot run without, and the Fair-mode
quadrant balance.

## Public surface

- `MapGenerator::generate(config, outGrid)` -- called by `Application::startGame`,
  `HeadlessSimulation`, and `aoc_mapgen`.
- `chooseStartPositions(grid, n, rng)` -- the game and the headless tool.
- `HexGrid` accessors and `visitLayers` -- read/written by simulation, render, save, debug.
- `computeLandmassSizes(grid)`, `Pathfinding::findPath(...)`, `HexCoord`/`AxialCoord` utilities.

## Internal structure

Top-level files own grid storage/geometry/gameplay; `gen/` holds the worldgen pipeline as
one header/source pair per stage (33 sources), and `gen/tectonics/` the plate simulation (12
sources). Verification tooling: `AOC_DUMP_LAKES`, `AOC_DUMP_SHELF`, `AOC_DUMP_GEOLOGY`
(the per-tile crust record as CSV, written to the path the variable names) and `AOC_DUMP_CLIMATE`
(latitude, temperature and precipitation per tile, likewise) env diagnostics;
`tools/mapgen_metrics.py` with committed per-phase
baselines under `tools/mapgen_baselines/`.

## Core types

`MapGenerator` -- [include/aoc/map/MapGenerator.hpp](../../../include/aoc/map/MapGenerator.hpp);
`TectonicState`, `Plate` -- [include/aoc/map/gen/tectonics/TectonicState.hpp](../../../include/aoc/map/gen/tectonics/TectonicState.hpp);
`Crust` -- [include/aoc/map/gen/tectonics/Crust.hpp](../../../include/aoc/map/gen/tectonics/Crust.hpp);
`HexGrid` -- [include/aoc/map/HexGrid.hpp](../../../include/aoc/map/HexGrid.hpp).

```mermaid
classDiagram
  class MapGenerator {
    +generate(Config, HexGrid)
  }
  class TectonicState {
    +plates
    +crust
    +seaLevelM
    +timeMy
  }
  class Plate {
    +worldFromPlate
    +omega
    +crustAt
  }
  class Crust {
    +thicknessKm
    +birthMy
    +type
  }
  class HexGrid {
    +terrain(idx)
    +plateId(idx)
    +boundaryTypeTile(idx)
    +visitLayers(fn)
  }
  MapGenerator --> TectonicState : simulates
  TectonicState --> Plate : moves
  Plate --> Crust : carries on its lattice
  MapGenerator --> HexGrid : samples onto
```

<!-- arch-doc: state-machines=none; ResourcePlacementMode and BrushMode are configuration enums, never transitioned -->
