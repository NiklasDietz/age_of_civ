/**
 * @file MapGenerator.cpp
 * @brief Runs the map generation stages in order. The stages themselves live in src/map/gen/.
 */

#include "aoc/map/MapGenerator.hpp"
#include "aoc/map/HexCoord.hpp"
#include "aoc/map/gen/Biogeography.hpp"
#include "aoc/map/gen/ClimateBiome.hpp"
#include "aoc/map/gen/CoastalErosion.hpp"
#include "aoc/map/gen/EarthSystem.hpp"
#include "aoc/map/gen/IceAndRock.hpp"
#include "aoc/map/gen/LakePurge.hpp"
#include "aoc/map/gen/Mappability.hpp"
#include "aoc/map/gen/Lakes.hpp"
#include "aoc/map/gen/PlanetLayers.hpp"
#include "aoc/map/gen/PlanetTiles.hpp"
#include "aoc/map/gen/Thresholds.hpp"
#include "aoc/map/gen/AtmosphereOcean.hpp"
#include "aoc/map/gen/BiomeSubtypes.hpp"
#include "aoc/map/gen/InsolationSlope.hpp"
#include "aoc/map/gen/EcoAnalytics.hpp"
#include "aoc/map/gen/SphereGeometry.hpp"
#include "aoc/map/gen/tectonics/MapFrame.hpp"
#include "aoc/map/gen/tectonics/Tectonics.hpp"
#include "aoc/core/Log.hpp"
#include "aoc/simulation/resource/ResourceTypes.hpp"
#include "aoc/simulation/map/Chokepoint.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace aoc::map {

namespace {

constexpr float ELEV_UNIT_TO_M  = 5000.0f; // metres per unit of the elevation map
constexpr float MOUNTAIN_PEAK_M = 2100.0f; // a land tile this high in its top quarter is Mountain

constexpr float CYCLE_MY     = 500.0f; // nominal length of one supercontinent cycle
constexpr int32_t MAX_CYCLES = 6;

constexpr int32_t GREENHOUSE_PHASE = 1;
constexpr int32_t ICEHOUSE_PHASE   = 2;
constexpr float GREENHOUSE_STAND_M = 100.0f;  // sea stand of an ice-free world
constexpr float ICEHOUSE_STAND_M   = -120.0f; // sea stand at a glacial maximum

/// The plate simulation that a map configuration asks for.
aoc::map::gen::tectonics::TectonicConfig tectonicConfigFor(const MapGenerator::Config& config,
                                                           uint64_t seed) {
    int32_t totalMy = MapGenerator::DEFAULT_TECTONIC_TOTAL_MY;
    if (config.tectonicEpochs > 0) {
        totalMy = config.tectonicEpochs * MapGenerator::MY_PER_EPOCH_TARGET;
    } else if (config.tectonicTotalMy > 0) {
        totalMy = config.tectonicTotalMy;
    }
    aoc::map::gen::tectonics::TectonicConfig tectonics;
    tectonics.seed   = seed;
    tectonics.cycles = std::clamp(
        static_cast<int32_t>(std::lround(static_cast<float>(totalMy) / CYCLE_MY)), 1, MAX_CYCLES);
    tectonics.continentCount = std::max(0, config.landPlateCount);
    tectonics.stopAfterMy =
        static_cast<float>(std::max(0, config.runEpochsLimit) * MapGenerator::MY_PER_EPOCH_TARGET);
    return tectonics;
}

/// How far the map's sea stands above the simulated one in a climate phase.
float climateStandM(int32_t climatePhase) {
    if (climatePhase == GREENHOUSE_PHASE) {
        return GREENHOUSE_STAND_M;
    }
    return climatePhase == ICEHOUSE_PHASE ? ICEHOUSE_STAND_M : 0.0f;
}

/// Writes the crust record of every tile as CSV to the file named by AOC_DUMP_GEOLOGY.
void dumpGeology(const HexGrid& grid, const gen::TileGeology& geology) {
    const char* path = std::getenv("AOC_DUMP_GEOLOGY");
    if (path == nullptr) {
        return;
    }
    std::FILE* file = std::fopen(path, "w");
    if (file == nullptr) {
        LOG_WARN("MapGenerator.cpp dumpGeology: cannot open '%s' for writing", path);
        return;
    }
    std::fputs("Col,Row,CrustAgeMy,SedimentM,ArcAgeMy,ArcSpanMy,OrogenyAgeMy,StackedKm,RiftAgeMy,"
               "PlumeAgeMy,StrataLatitudeSin\n",
               file);
    for (std::size_t tile = 0; tile < geology.crustAgeMy.size(); ++tile) {
        const int32_t index = static_cast<int32_t>(tile);
        std::fprintf(file, "%d,%d,%.0f,%.0f,%.0f,%.1f,%.0f,%.2f,%.0f,%.0f,%.3f\n",
                     index % grid.width(), index / grid.width(),
                     static_cast<double>(geology.crustAgeMy[tile]),
                     static_cast<double>(geology.sedimentM[tile]),
                     static_cast<double>(geology.arcAgeMy[tile]),
                     static_cast<double>(geology.arcSpanMy[tile]),
                     static_cast<double>(geology.orogenyAgeMy[tile]),
                     static_cast<double>(geology.stackedKm[tile]),
                     static_cast<double>(geology.riftAgeMy[tile]),
                     static_cast<double>(geology.plumeAgeMy[tile]),
                     static_cast<double>(geology.strataLatitudeSin[tile]));
    }
    std::fclose(file);
}

/// Writes the mean annual climate of every tile as CSV to the file named by AOC_DUMP_CLIMATE.
void dumpClimate(const HexGrid& grid, const gen::TileClimate& climate) {
    const char* path = std::getenv("AOC_DUMP_CLIMATE");
    if (path == nullptr) {
        return;
    }
    std::FILE* file = std::fopen(path, "w");
    if (file == nullptr) {
        LOG_WARN("MapGenerator.cpp dumpClimate: cannot open '%s' for writing", path);
        return;
    }
    std::fputs("Col,Row,LatDeg,TemperatureC,PrecipitationMm\n", file);
    for (std::size_t tile = 0; tile < climate.temperatureC.size(); ++tile) {
        const int32_t index = static_cast<int32_t>(tile);
        const int32_t row   = index / grid.width();
        std::fprintf(file, "%d,%d,%.1f,%.1f,%.0f\n", index % grid.width(), row,
                     static_cast<double>(grid.rowLatitudeDeg(row)),
                     static_cast<double>(climate.temperatureC[tile]),
                     static_cast<double>(climate.precipitationMm[tile]));
    }
    std::fclose(file);
}

} // namespace

// ============================================================================
// Generation steps
// ============================================================================

void MapGenerator::generate(const Config& config, HexGrid& outGrid) {
    outGrid.initialize(config.width, config.height, config.topology);

    // True latitude per grid row, from the SAME projection the terrain is
    // sampled through. Must be set before assignTerrain, because every
    // climate / biogeography pass downstream reads it. Previously each pass
    // reconstructed latitude as `2 * |row/height - 0.5|`, which assumes row is
    // linear in latitude -- true for no projection here, so climate zones were
    // placed 8-19 degrees away from the terrain they describe.
    {
        std::vector<float> rowLat(static_cast<std::size_t>(config.height), 0.0f);
        for (int32_t row = 0; row < config.height; ++row) {
            const float ny = (static_cast<float>(row) + 0.5f) / static_cast<float>(config.height);
            // Sample at the row's mid-longitude: latitude is a function of the
            // row alone for every projection offered, and mid-map is inside the
            // valid domain of all of them (Mollweide's ellipse included).
            const aoc::map::gen::MollweideInverseResult inv =
                aoc::map::gen::projectionInverse(config.projection, 0.5f, ny);
            rowLat[static_cast<std::size_t>(row)] = inv.valid ? inv.coord.latDeg : 0.0f;
        }
        outGrid.setRowLatitudes(std::move(rowLat));
    }

    aoc::Random rng(config.seed);

    // Coarse-grained per-stage timing. Each stage logs at DEBUG; one INFO
    // summary at the end of generate() shows release builds where the ~45 s
    // go (assign-terrain, i.e. the tectonic sphere simulation).
    using PerfClock                    = std::chrono::steady_clock;
    const PerfClock::time_point tStart = PerfClock::now();
    PerfClock::time_point tPrev        = tStart;
    std::string stageSummary;
    auto logStage = [&tStart, &tPrev, &stageSummary](const char* name) {
        const PerfClock::time_point now = PerfClock::now();
        const long long stageMs         = static_cast<long long>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now - tPrev).count());
        [[maybe_unused]] const long long totalMs = static_cast<long long>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now - tStart).count());
        tPrev = now;
        LOG_DEBUG("[mapgen] %lld ms total, stage %s: %lld ms", totalMs, name, stageMs);
        if (!stageSummary.empty()) {
            stageSummary += ", ";
        }
        stageSummary += name;
        stageSummary += ' ';
        stageSummary += std::to_string(stageMs);
        stageSummary += " ms";
    };

    // 2026-05-03: LandWithSeas removed. Only Continents path remains; it
    // runs the standard tectonic-plate pipeline (assignTerrain → coastline
    // smoothing → features → rivers → wonders).
    TerrainFields terrainFields;
    assignTerrain(config, outGrid, rng, terrainFields);
    logStage("assign-terrain");
    smoothCoastlines(outGrid, terrainFields);
    logStage("smooth-coastlines");
    assignFeatures(config, outGrid, rng);
    logStage("assign-features");
    aoc::Random riverRng(config.seed ^ 0x52495645u); // "RIVE"
    generateRivers(outGrid, riverRng);
    logStage("generate-rivers");
    placeNaturalWonders(outGrid, rng);
    logStage("natural-wonders");

    // Resource placement policy is orthogonal to terrain style.  Realistic
    // uses geology/basic rules keyed off mapType.  Random overrides with a
    // uniform per-tile chance.  Fair runs the realistic pass; the regional
    // rebalance (balanceResourcesFair) runs later, once starts are chosen.
    // 2026-05-02: geology pass now runs for every map type, not just
    // LandWithSeas. Continent / Pangaea / Fractal / Realistic etc. were
    // falling back to placeBasicResources() which never seeded any of the
    // 16 Session-8 specialty goods (NICKEL, COBALT, HELIUM, PLATINUM,
    // SULFUR, GYPSUM, FLUORITE, DOLOMITE, BARITE, ALLUVIAL_GOLD,
    // BEACH_PLACER, PYRITE, PHOSPHATE, VMS_ORE, SKARN_ORE, MVT_ORE),
    // making the matching production recipes unreachable on those maps.
    switch (config.placement) {
    case ResourcePlacementMode::Random:
        placeRandomResources(config, outGrid, rng);
        break;
    case ResourcePlacementMode::Fair:
        placeGeologyResources(config, outGrid, terrainFields.geology, rng);
        break;
    case ResourcePlacementMode::Realistic:
    default:
        placeGeologyResources(config, outGrid, terrainFields.geology, rng);
        break;
    }
    logStage("resource-placement-DONE");
    dumpGeology(outGrid, terrainFields.geology);
    dumpClimate(outGrid, terrainFields.climate);

    // Natural fish spots: seed FISH on ShallowWater tiles.
    // Coast terrain is no longer generated; all shallow water is ShallowWater.
    {
        aoc::Random fishRng(config.seed ^ 0x46495348u); // "FISH"
        const int32_t tiles = outGrid.tileCount();
        for (int32_t i = 0; i < tiles; ++i) {
            const TerrainType t = outGrid.terrain(i);
            if (t != TerrainType::ShallowWater) {
                continue;
            }
            if (outGrid.resource(i).isValid()) {
                continue;
            }
            constexpr float p = 0.04f;
            if (fishRng.chance(p)) {
                outGrid.setResource(i, ResourceId{aoc::sim::goods::FISH});
                outGrid.setReserves(i, aoc::sim::defaultReserves(aoc::sim::goods::FISH));
            }
        }
    }

    // Detect strategic chokepoints after all terrain is finalized
    aoc::sim::detectChokepoints(outGrid);
    logStage("fish-chokepoints");
    LOG_INFO("[mapgen] stages: %s", stageSummary.c_str());
}

void MapGenerator::assignTerrain(const Config& config, HexGrid& grid, aoc::Random& rng,
                                 TerrainFields& outFields) {
    const int32_t width  = grid.width();
    const int32_t height = grid.height();
    const bool cylSim    = (config.topology == MapTopology::Cylindrical);

    const uint64_t planetSeed = rng.next();
    const aoc::map::gen::tectonics::TectonicWorld world =
        aoc::map::gen::tectonics::simulateTectonics(tectonicConfigFor(config, planetSeed));
    const aoc::map::gen::TileLayout layout{width,
                                           height,
                                           config.projection,
                                           aoc::map::gen::tectonics::chooseMapFrame(world),
                                           planetSeed,
                                           climateStandM(config.climatePhase)};
    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, layout);
    aoc::map::gen::publishPlanet(world, layout, tiles, grid);
    outFields.geology = tiles.geology;

    const std::size_t tileCount = static_cast<std::size_t>(grid.tileCount());
    std::vector<float> elevationMap(tileCount);
    std::vector<float> orogeny(tileCount, 0.0f);
    for (std::size_t tile = 0; tile < tileCount; ++tile) {
        const float heightM = tiles.elevationM[tile];
        elevationMap[tile]  = heightM / ELEV_UNIT_TO_M;
        orogeny[tile]       = heightM >= 0.0f && tiles.peakM[tile] >= MOUNTAIN_PEAK_M ? 1.0f : 0.0f;
    }
    std::vector<float> contFracTile     = tiles.continentalShare;
    std::vector<float> shelfSubgridTile = tiles.shelfShare;
    const std::vector<float>& sediment  = grid.sedimentDepth();
    std::vector<uint8_t> rockTypeTile(tileCount, 0);
    const std::vector<uint8_t> ophioliteMask(tileCount, 0);

    // 2026-05-03: water threshold + distance-to-coast extracted to
    // gen/Thresholds.cpp.
    aoc::map::gen::ThresholdResult thresholds;
    aoc::map::gen::runThresholdComputation(grid, config.seaLevelDelta, elevationMap, thresholds);
    std::vector<int32_t>& distFromCoast = thresholds.distFromCoast;
    const float waterThreshold          = thresholds.waterThreshold;

    // 2026-05-03: 2-D climate model + biome assignment extracted to
    // gen/ClimateBiome.cpp.
    aoc::map::gen::runClimateBiomePass(grid, config, rng, elevationMap, distFromCoast, orogeny,
                                       thresholds.isWater, waterThreshold, outFields.climate);

    // Rain shadows come from the upwind precipitation trace (gen/Precipitation.cpp); no post-pass.
    (void)config;

    // 2026-05-03: ice-sheet + rock-type extracted to gen/IceAndRock.cpp.
    if (config.mapType == MapType::Continents) {
        aoc::map::gen::runIceSheetExpansion(grid);
        aoc::map::gen::runRockTypeAssignment(grid, ophioliteMask, sediment, rockTypeTile);
    }

    // ============================================================
    // EARTH-SYSTEM POST-PASSES (lakes / volcanism / hazard /
    // upwelling / deltas / salt flats / mountain glaciers). All
    // driven by the real tectonic + climate data computed earlier;
    // populate per-tile vectors that the game mechanics + overlays
    // can read.
    // ============================================================
    if (config.mapType == MapType::Continents) {
        // 2026-05-03: EARTH-SYSTEM POST-PASSES (lakes through wetlands)
        // extracted to gen/EarthSystem.cpp.
        aoc::map::gen::EarthSystemOutputs esOut;
        aoc::map::gen::runEarthSystemPasses(grid, cylSim, sediment, esOut);
        std::vector<uint8_t>& volcanism = esOut.volcanism;
        std::vector<uint8_t>& hazard    = esOut.hazard;
        std::vector<uint8_t>& lakeFlag  = esOut.lakeFlag;
        std::vector<uint8_t>& upwelling = esOut.upwelling;

        // LAKES. Every closed depression fills to its spill point; what is left
        // under water is a lake. See gen/Lakes.cpp -- until 2026-07-27 the only
        // writer of `lakeFlag` was an unreachable branch, so every world had
        // zero lakes and every pass below that read the flag did nothing.
        //
        // Must run AFTER runEarthSystemPasses, which assign()s lakeFlag to zero,
        // and BEFORE the BiomeSubtypes input, which consumes it.
        {
            // Depth floor, chosen from the measured depression depths
            // (AOC_DUMP_LAKES, seeds 42/7/100/200/777): p50 is 26-48 m, p90
            // 119-253 m, p99 396-465 m (measured on the previous simulation's
            // 0.5-degree raster). A 57 km lattice resampled to 100-300 km
            // tiles, plus the +/-400 m coastal detail band, cannot
            // resolve a closed depression of a few tens of metres -- roughly the
            // lower half of the raw distribution is reconstruction error, not
            // terrain. Real lake basins are far deeper (Baikal 1642 m, Caspian
            // 1025 m, the Great Lakes 64-406 m), so 50 m is a conservative floor
            // that still admits genuinely shallow basins like Chad.
            //
            // Measured outcome at 50 m: 1-26 basins and 4-209 tiles per seed,
            // i.e. 0.4-5.0 % of land and 2.7 % on average against Earth's ~1.8 %.
            // A 100 m floor would give a tighter 1.0 % but leaves two of the five
            // seeds with no lakes at all, which is the failure this replaced.
            //
            // 4 tiles is the smallest basin that is a basin rather than one pit
            // cell and its immediate neighbours.
            constexpr float LAKE_MIN_DEPTH_M = 50.0f;
            const aoc::map::gen::LakeResult lakes =
                aoc::map::gen::findEndorheicLakes(grid, elevationMap, waterThreshold,
                                                  LAKE_MIN_DEPTH_M, aoc::map::gen::MIN_LAKE_TILES);
            for (int32_t i = 0; i < width * height; ++i) {
                if (lakes.lakeFlag[static_cast<std::size_t>(i)] == 0u) {
                    continue;
                }
                lakeFlag[static_cast<std::size_t>(i)] = 1u;
                // There is no Lake terrain type; inland water is ShallowWater
                // plus the flag, which is the representation the dead code
                // intended and every consumer already expects.
                grid.setTerrain(i, TerrainType::ShallowWater);
                grid.setElevation(i, -1);
                grid.setFeature(i, FeatureType::None);
            }
            LOG_DEBUG("[mapgen] lakes: %d basins, %d tiles", lakes.lakeCount, lakes.floodedTiles);

            if (std::getenv("AOC_DUMP_LAKES") != nullptr) {
                // Depression depths with the floor removed, so LAKE_MIN_DEPTH_M
                // is set against the depths this elevation field contains rather
                // than assumed, plus what each candidate floor would select.
                const aoc::map::gen::LakeResult all =
                    aoc::map::gen::findEndorheicLakes(grid, elevationMap, waterThreshold, 0.0f, 1);
                std::vector<float> depths;
                for (const float d : all.lakeDepthM) {
                    if (d > 0.0f) {
                        depths.push_back(d);
                    }
                }
                std::sort(depths.begin(), depths.end());
                std::fprintf(stderr, "[lakes] %zu tiles in a closed depression", depths.size());
                for (const int32_t p : {50, 75, 90, 99}) {
                    if (depths.empty()) {
                        break;
                    }
                    const std::size_t k =
                        std::min(depths.size() - 1,
                                 static_cast<std::size_t>(static_cast<double>(p) / 100.0 *
                                                          static_cast<double>(depths.size() - 1)));
                    std::fprintf(stderr, "  p%d=%.0fm", p, static_cast<double>(depths[k]));
                }
                std::fprintf(stderr, "\n[lakes] basins/tiles vs depth floor:");
                for (const float floorM : {10.0f, 50.0f, 100.0f, 200.0f, 400.0f}) {
                    const aoc::map::gen::LakeResult r = aoc::map::gen::findEndorheicLakes(
                        grid, elevationMap, waterThreshold, floorM, aoc::map::gen::MIN_LAKE_TILES);
                    std::fprintf(stderr, "  %.0fm=%d/%d", static_cast<double>(floorM), r.lakeCount,
                                 r.floodedTiles);
                }
                std::fprintf(stderr, "\n");
            }
        }

        // 2026-05-03: metamorphic core complex extracted to gen/Biogeography.cpp.
        aoc::map::gen::runMetamorphicCoreComplex(grid, cylSim);

        // 2026-05-03: SESSION 3 extracted to gen/Session3.cpp.
        aoc::map::gen::AtmosphereOceanOutputs s3out;
        aoc::map::gen::runAtmosphereOcean(grid, cylSim, s3out);
        std::vector<float>& cloudCover = s3out.cloudCover;
        std::vector<uint8_t>& flowDir  = s3out.flowDir;

        // 2026-05-03: SESSION 4 extracted to gen/Session4.cpp.
        aoc::map::gen::BiomeSubtypesInputs s4in;
        s4in.cylindrical = cylSim;
        s4in.lakeFlag    = &lakeFlag;
        s4in.volcanism   = &volcanism;
        s4in.hazard      = &hazard;
        s4in.upwelling   = &upwelling;
        aoc::map::gen::BiomeSubtypesOutputs s4out;
        aoc::map::gen::runBiomeSubtypes(grid, s4in, s4out);
        std::vector<uint8_t>& bSub     = s4out.bSub;
        std::vector<uint8_t>& wildlife = s4out.wildlife;

        // 2026-05-03: coral reef placement extracted to gen/Mappability.cpp.
        aoc::map::gen::runCoralReef(grid, bSub);

        // 2026-05-03: SESSION 13 extracted to gen/Session13.cpp.
        aoc::map::gen::runInsolationSlope(grid, config.axialTilt);

        // Cloud cover is stored before runEcoAnalytics, which reads it for aridity.
        grid.setCloudCover(std::move(cloudCover));

        // 2026-05-03: SESSION 17 extracted to gen/Session17.cpp.
        aoc::map::gen::runEcoAnalytics(grid);

        grid.setBiomeSubtype(std::move(bSub));
        grid.setWildlife(std::move(wildlife));

        grid.setFlowDir(std::move(flowDir));

        grid.setVolcanism(volcanism);
        grid.setLakeFlag(lakeFlag);
    }

    // Erosion pass: connected-component flood fill on land. Components
    // smaller than MIN_ISLAND_SIZE tiles get drowned (converted to
    // Ocean) -- clears single-tile confetti along continental shelves.
    {
        // 2026-07-05: fixed at 4 tiles (was clamp(12 + totalMy/200,
        // 12, 50) = 27 at the 3 Gy default, ~1.4M km2 at Standard
        // scale -- everything below Greenland drowned, no archipelagos
        // possible and every hotspot island purged). Earth's island
        // inventory is dominated by small features; 4 keeps 1-3-tile
        // flecks out while letting Japan/Indonesia-scale groups
        // survive. Capital placement is guarded separately by a
        // minimum-landmass check at start-position selection.
        constexpr int32_t MIN_ISLAND_SIZE = 4;
        std::vector<int32_t> compId(static_cast<std::size_t>(width * height), -1);
        std::vector<int32_t> bfs;
        bfs.reserve(static_cast<std::size_t>(width * height));
        int32_t nextId = 0;
        std::vector<int32_t> compSize;
        for (int32_t i = 0; i < width * height; ++i) {
            if (compId[static_cast<std::size_t>(i)] >= 0) {
                continue;
            }
            if (isWater(grid.terrain(i))) {
                continue;
            }
            compId[static_cast<std::size_t>(i)] = nextId;
            int32_t size                        = 0;
            bfs.clear();
            bfs.push_back(i);
            while (!bfs.empty()) {
                const int32_t idx = bfs.back();
                bfs.pop_back();
                ++size;
                const int32_t col        = idx % width;
                const int32_t row        = idx / width;
                const hex::AxialCoord ax = hex::offsetToAxial({col, row});
                for (const hex::AxialCoord& n : hex::neighbors(ax)) {
                    if (!grid.isValid(n)) {
                        continue;
                    }
                    const int32_t ni = grid.toIndex(n);
                    if (compId[static_cast<std::size_t>(ni)] >= 0) {
                        continue;
                    }
                    if (isWater(grid.terrain(ni))) {
                        continue;
                    }
                    compId[static_cast<std::size_t>(ni)] = nextId;
                    bfs.push_back(ni);
                }
            }
            compSize.push_back(size);
            ++nextId;
        }
        // Drown sub-threshold land components.
        for (int32_t i = 0; i < width * height; ++i) {
            const int32_t cid = compId[static_cast<std::size_t>(i)];
            if (cid < 0) {
                continue;
            }
            if (compSize[static_cast<std::size_t>(cid)] < MIN_ISLAND_SIZE) {
                grid.setTerrain(i, TerrainType::Ocean);
                grid.setElevation(i, -1);
                // Clear any feature (Hills/Forest/Jungle) -- drowned
                // land mustn't carry land-only features into the ocean.
                grid.setFeature(i, FeatureType::None);
            }
        }
    }

    // 2026-05-03: lake-purge + coastal-arm erosion extracted to gen/.
    aoc::map::gen::runLakePurge(grid, cylSim);
    aoc::map::gen::runCoastalErosion(grid);

    // Hand the metric elevation field to the passes that need real depth.
    outFields.elevationMap         = std::move(elevationMap);
    outFields.continentalFraction  = std::move(contFracTile);
    outFields.shelfSubgridFraction = std::move(shelfSubgridTile);
    outFields.waterThreshold       = waterThreshold;
}

// smoothCoastlines, assignFeatures, placeNaturalWonders moved to src/map/gen/Features.cpp.
// generateRivers moved to src/map/gen/Rivers.cpp.

// ============================================================================

// Resource-placement passes moved to src/map/gen/Resources.cpp.

} // namespace aoc::map
