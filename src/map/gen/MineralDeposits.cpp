/**
 * @file MineralDeposits.cpp
 * @brief Ore settings read off the crust record and the surface, the deposit model of every
 * mineral, and the draw that fills each mineral's quota.
 */

#include "aoc/map/gen/MineralDeposits.hpp"

#include "aoc/map/HexCoord.hpp"
#include "aoc/map/HexGrid.hpp"
#include "aoc/map/gen/Lakes.hpp"
#include "aoc/map/gen/Noise.hpp"
#include "aoc/simulation/resource/ResourceTypes.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <vector>

namespace aoc::map::gen {

namespace {

constexpr float ARC_MIN_SPAN_MY    = 20.0f;  // a shorter-lived arc leaves no ore worth a tile
constexpr float ARC_FULL_SPAN_MY   = 200.0f; // an arc that burned this long is fully endowed
constexpr float ARC_YOUNG_MY       = 40.0f;  // quiet no longer than this, it keeps its shallow ores
constexpr float ARC_OLD_MY         = 180.0f; // quiet this long, only its roots are left
constexpr float SUTURE_MIN_KM      = 2.0f;
constexpr float SUTURE_FULL_KM     = 80.0f;
constexpr float CRATON_YOUNGEST_MY = 1500.0f;
constexpr float CRATON_FULL_MY     = 3200.0f;
constexpr float QUIET_FROM_MY      = 150.0f; // crust disturbed later than this is no craton
constexpr float QUIET_FULL_MY      = 450.0f;
constexpr float RIFT_FRESH_MY      = 150.0f;
constexpr float RIFT_GONE_MY       = 450.0f;
constexpr float PLUME_FRESH_MY     = 100.0f;
constexpr float PLUME_GONE_MY      = 600.0f;
constexpr float BASIN_MIN_M        = 500.0f;
constexpr float BASIN_FULL_M       = 6000.0f;
constexpr float RAD_TO_DEG         = 57.29578f;

constexpr float TROPIC_LATITUDE_FRACTION = 0.27f; // of the way to the pole, about 24 degrees
constexpr float SEASONAL_TROPICS_SHARE   = 0.6f;  // laterite outside the rain forest
constexpr float BEACH_FLOOR              = 0.25f; // beach sand below young soft rock

constexpr float MIN_SCORE       = 0.05f;   // tiles that fit a model worse than this never hold it
constexpr float MIN_DRAW        = 1.0e-6f; // keeps the logarithm of a draw finite
constexpr float PROVINCE_TILES  = 8.0f;    // width of a rich or barren stretch of a belt
constexpr float RICHNESS_FLOOR  = 0.1f;    // draw weight left in a barren stretch
constexpr float NOISE_OFFSET    = 64.0f;   // keeps noise lattice coordinates positive
constexpr float TWO_PI          = 6.2831853f;
constexpr float PER_THOUSAND    = 1000.0f;
constexpr std::size_t MAX_TERMS = 5;

/// A belt of latitude with soft edges, in degrees from the equator.
struct Belt {
    float from     = 0.0f;
    float fullFrom = 0.0f;
    float fullTo   = 0.0f;
    float to       = 0.0f;
};

constexpr Belt EQUATOR_RAIN{-1.0f, 0.0f, 10.0f, 18.0f};
constexpr Belt TEMPERATE_RAIN{38.0f, 45.0f, 58.0f, 66.0f};
constexpr Belt SUBTROPIC_DRY{12.0f, 18.0f, 32.0f, 38.0f};
constexpr Belt WARM_SEAS{-1.0f, 0.0f, 35.0f, 50.0f};

/// One setting a deposit forms in, and how good a deposit that setting at full strength makes.
struct Term {
    OreSetting setting = OreSetting::Count;
    float weight       = 0.0f;
};

/// Where one mineral forms and how much of the land it should cover.
struct DepositModel {
    uint16_t good         = 0;
    float perThousandLand = 0.0f;
    std::array<Term, MAX_TERMS> terms{};
};

/// The models in the order they claim tiles: the pickiest minerals first.
constexpr std::array<DepositModel, 32> MODELS{{
    {aoc::sim::goods::ALLUVIAL_GOLD, 2.2f, {{{OreSetting::GoldPlacer, 1.0f}}}},
    {aoc::sim::goods::BEACH_PLACER, 2.1f, {{{OreSetting::BeachSand, 1.0f}}}},
    {aoc::sim::goods::LITHIUM, 1.5f, {{{OreSetting::SaltPan, 1.0f}, {OreSetting::Craton, 0.3f}}}},
    {aoc::sim::goods::GEMS,
     6.5f,
     {{{OreSetting::Kimberlite, 1.0f}, {OreSetting::Suture, 0.7f}, {OreSetting::Craton, 0.35f}}}},
    {aoc::sim::goods::PLATINUM,
     4.2f,
     {{{OreSetting::PlumeTrack, 1.0f}, {OreSetting::Suture, 0.6f}, {OreSetting::Craton, 0.3f}}}},
    {aoc::sim::goods::RARE_EARTH,
     2.0f,
     {{{OreSetting::PlumeTrack, 1.0f},
       {OreSetting::RiftedMargin, 0.8f},
       {OreSetting::Laterite, 0.3f}}}},
    {aoc::sim::goods::NICKEL,
     10.0f,
     {{{OreSetting::NickelLaterite, 1.0f},
       {OreSetting::PlumeTrack, 0.9f},
       {OreSetting::Suture, 0.6f},
       {OreSetting::Craton, 0.4f}}}},
    {aoc::sim::goods::COBALT,
     4.9f,
     {{{OreSetting::NickelLaterite, 1.0f},
       {OreSetting::RiftBasin, 0.8f},
       {OreSetting::PlumeTrack, 0.6f},
       {OreSetting::Suture, 0.5f}}}},
    {aoc::sim::goods::TIN,
     4.5f,
     {{{OreSetting::OldArc, 1.0f}, {OreSetting::Suture, 0.7f}, {OreSetting::YoungArc, 0.4f}}}},
    {aoc::sim::goods::FLUORITE,
     1.5f,
     {{{OreSetting::RiftedMargin, 1.0f}, {OreSetting::OldArc, 0.6f}}}},
    {aoc::sim::goods::VMS_ORE,
     2.0f,
     {{{OreSetting::Suture, 1.0f}, {OreSetting::YoungArc, 0.6f}, {OreSetting::OldArc, 0.6f}}}},
    {aoc::sim::goods::SKARN_ORE,
     2.0f,
     {{{OreSetting::ArcBasin, 1.0f}, {OreSetting::OldArc, 0.4f}, {OreSetting::YoungArc, 0.4f}}}},
    {aoc::sim::goods::SILVER_ORE,
     10.5f,
     {{{OreSetting::YoungArc, 1.0f}, {OreSetting::OldArc, 0.7f}, {OreSetting::Suture, 0.5f}}}},
    {aoc::sim::goods::GOLD_ORE,
     20.0f,
     {{{OreSetting::Suture, 1.0f},
       {OreSetting::YoungArc, 0.9f},
       {OreSetting::OldArc, 0.8f},
       {OreSetting::Craton, 0.7f}}}},
    {aoc::sim::goods::COPPER_ORE,
     22.0f,
     {{{OreSetting::YoungArc, 1.0f},
       {OreSetting::OldArc, 0.7f},
       {OreSetting::Suture, 0.5f},
       {OreSetting::RiftBasin, 0.5f}}}},
    {aoc::sim::goods::URANIUM,
     12.0f,
     {{{OreSetting::Craton, 1.0f}, {OreSetting::CratonBasin, 0.8f}, {OreSetting::OldArc, 0.3f}}}},
    {aoc::sim::goods::SULFUR,
     10.0f,
     {{{OreSetting::YoungArc, 1.0f}, {OreSetting::Evaporite, 0.7f}}}},
    {aoc::sim::goods::SALT, 6.0f, {{{OreSetting::Evaporite, 1.0f}, {OreSetting::SaltPan, 0.8f}}}},
    {aoc::sim::goods::GYPSUM, 4.5f, {{{OreSetting::Evaporite, 1.0f}}}},
    {aoc::sim::goods::NITER, 8.5f, {{{OreSetting::Desert, 1.0f}, {OreSetting::Evaporite, 0.4f}}}},
    {aoc::sim::goods::PHOSPHATE,
     1.5f,
     {{{OreSetting::UpwellingCoast, 1.0f}, {OreSetting::WarmShelf, 0.4f}}}},
    {aoc::sim::goods::DOLOMITE, 2.0f, {{{OreSetting::WarmShelf, 1.0f}}}},
    {aoc::sim::goods::MVT_ORE,
     9.3f,
     {{{OreSetting::WarmShelf, 1.0f}, {OreSetting::RiftBasin, 0.6f}}}},
    {aoc::sim::goods::HELIUM, 2.0f, {{{OreSetting::CratonBasin, 1.0f}}}},
    {aoc::sim::goods::BARITE,
     7.9f,
     {{{OreSetting::RiftBasin, 1.0f}, {OreSetting::Basin, 0.6f}, {OreSetting::OldArc, 0.5f}}}},
    {aoc::sim::goods::PYRITE,
     7.3f,
     {{{OreSetting::Suture, 1.0f},
       {OreSetting::YoungArc, 0.7f},
       {OreSetting::CoalSwamp, 0.6f},
       {OreSetting::Basin, 0.4f}}}},
    {aoc::sim::goods::ALUMINUM, 6.0f, {{{OreSetting::Laterite, 1.0f}}}},
    {aoc::sim::goods::COAL, 22.5f, {{{OreSetting::CoalSwamp, 1.0f}}}},
    {aoc::sim::goods::OIL,
     58.0f,
     {{{OreSetting::RiftBasin, 1.0f}, {OreSetting::WarmShelf, 1.0f}, {OreSetting::Basin, 0.5f}}}},
    {aoc::sim::goods::NATURAL_GAS,
     30.5f,
     {{{OreSetting::RiftBasin, 0.9f},
       {OreSetting::WarmShelf, 0.9f},
       {OreSetting::CoalSwamp, 0.8f},
       {OreSetting::Basin, 0.5f}}}},
    {aoc::sim::goods::IRON_ORE,
     33.3f,
     {{{OreSetting::Craton, 1.0f},
       {OreSetting::OldArc, 0.5f},
       {OreSetting::Suture, 0.4f},
       {OreSetting::YoungArc, 0.3f},
       {OreSetting::Basin, 0.25f}}}},
    {aoc::sim::goods::STONE,
     26.0f,
     {{{OreSetting::Upland, 1.0f},
       {OreSetting::Craton, 0.5f},
       {OreSetting::OldArc, 0.5f},
       {OreSetting::Suture, 0.5f}}}},
}};

/// A free tile's draw for one good; the smallest keys win.
struct Draw {
    float key    = 0.0f;
    int32_t tile = 0;
};

float ramp(float value, float from, float to) {
    return std::clamp((value - from) / (to - from), 0.0f, 1.0f);
}

float within(const Belt& belt, float latitudeDeg) {
    return std::min(ramp(latitudeDeg, belt.from, belt.fullFrom),
                    1.0f - ramp(latitudeDeg, belt.fullTo, belt.to));
}

const DepositModel* modelOf(uint16_t goodId) {
    const std::array<DepositModel, MODELS.size()>::const_iterator found =
        std::find_if(MODELS.begin(), MODELS.end(),
                     [goodId](const DepositModel& model) { return model.good == goodId; });
    return found == MODELS.end() ? nullptr : &*found;
}

float scoreOf(const DepositModel& model, const OreSettings& settings) {
    float best = 0.0f;
    for (const Term& term : model.terms) {
        if (term.setting != OreSetting::Count) {
            best = std::max(best, term.weight * settings.of(term.setting));
        }
    }
    return best;
}

/// Whether a neighbour of `tile` is water of the asked kind: a lake, or else the sea.
bool touchesWater(const HexGrid& grid, int32_t tile, bool lake) {
    const std::vector<uint8_t>& lakeFlag = grid.lakeFlag();
    for (const hex::AxialCoord& neighbor : hex::neighbors(grid.toAxial(tile))) {
        if (!grid.isValid(neighbor)) {
            continue;
        }
        const std::size_t there = static_cast<std::size_t>(grid.toIndex(neighbor));
        const bool isLake       = there < lakeFlag.size() && lakeFlag[there] != 0;
        if (isWater(grid.terrain(static_cast<int32_t>(there))) && isLake == lake) {
            return true;
        }
    }
    return false;
}

/// Whether the tile is land left where a lake dried up.
bool isDriedLakeBed(const HexGrid& grid, int32_t tile) {
    const std::vector<uint8_t>& lakeFlag = grid.lakeFlag();
    const std::size_t at                 = static_cast<std::size_t>(tile);
    return at < lakeFlag.size() && lakeFlag[at] == DRIED_LAKE_BED;
}

/// How strongly today's climate rots the tile's rock into laterite, 0 to 1.
float hotWetClimate(const HexGrid& grid, int32_t tile) {
    const TerrainType terrain = grid.terrain(tile);
    const bool green          = terrain == TerrainType::Grassland || terrain == TerrainType::Plains;
    if (!green || grid.latitudeFraction(tile / grid.width()) > TROPIC_LATITUDE_FRACTION) {
        return 0.0f;
    }
    return grid.feature(tile) == FeatureType::Jungle ? 1.0f : SEASONAL_TROPICS_SHARE;
}

/// Adds the settings that depend on the tile's surface and its neighbours' water.
void addSurfaceSettings(const HexGrid& grid, int32_t tile, OreSettings& settings) {
    const bool seaShore = touchesWater(grid, tile, false);
    const bool desert   = grid.terrain(tile) == TerrainType::Desert;
    const float hotWet  = hotWetClimate(grid, tile);
    const float hardRock =
        std::max({settings.of(OreSetting::Craton), settings.of(OreSetting::OldArc),
                  settings.of(OreSetting::Suture)});
    settings.set(OreSetting::UpwellingCoast, seaShore ? settings.of(OreSetting::WarmShelf) : 0.0f);
    settings.set(OreSetting::Laterite, hotWet);
    settings.set(OreSetting::NickelLaterite, hotWet * settings.of(OreSetting::Suture));
    settings.set(OreSetting::Desert, desert ? 1.0f : 0.0f);
    const bool saltPan = isDriedLakeBed(grid, tile) || (desert && touchesWater(grid, tile, true));
    settings.set(OreSetting::SaltPan, saltPan ? 1.0f : 0.0f);
    settings.set(OreSetting::BeachSand, seaShore ? lerp(BEACH_FLOOR, 1.0f, hardRock) : 0.0f);
    settings.set(OreSetting::Upland, grid.feature(tile) == FeatureType::Hills ? 1.0f : 0.0f);
}

/// River tiles pick up gold from the richest gold-bearing rock among themselves and neighbours.
void addGoldPlacers(const HexGrid& grid, std::vector<OreSettings>& settings) {
    const DepositModel& lode = *modelOf(aoc::sim::goods::GOLD_ORE);
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        if (grid.riverEdges(tile) == 0) {
            continue;
        }
        float richest = scoreOf(lode, settings[static_cast<std::size_t>(tile)]);
        for (const hex::AxialCoord& neighbor : hex::neighbors(grid.toAxial(tile))) {
            if (grid.isValid(neighbor)) {
                const std::size_t there = static_cast<std::size_t>(grid.toIndex(neighbor));
                richest                 = std::max(richest, scoreOf(lode, settings[there]));
            }
        }
        settings[static_cast<std::size_t>(tile)].set(OreSetting::GoldPlacer, richest);
    }
}

std::vector<OreSettings> allSettings(const HexGrid& grid, const TileGeology& geology) {
    std::vector<OreSettings> settings(static_cast<std::size_t>(grid.tileCount()));
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        if (isWater(grid.terrain(tile))) {
            continue;
        }
        OreSettings& here = settings[static_cast<std::size_t>(tile)];
        here              = crustSettings(geology, static_cast<std::size_t>(tile));
        addSurfaceSettings(grid, tile, here);
    }
    addGoldPlacers(grid, settings);
    return settings;
}

/// Whether a builder standing on open land can reach the mountain tile.
bool hasOpenLandNeighbor(const HexGrid& grid, int32_t tile) {
    for (const hex::AxialCoord& neighbor : hex::neighbors(grid.toAxial(tile))) {
        if (!grid.isValid(neighbor)) {
            continue;
        }
        const TerrainType terrain = grid.terrain(grid.toIndex(neighbor));
        if (!isWater(terrain) && terrain != TerrainType::Mountain) {
            return true;
        }
    }
    return false;
}

/// Whether the good may be put on the tile: free land, and mountains only for mountain metals.
bool isFree(const HexGrid& grid, int32_t tile, uint16_t goodId) {
    const TerrainType terrain = grid.terrain(tile);
    if (isWater(terrain) || grid.resource(tile).isValid() ||
        grid.naturalWonder(tile) != NaturalWonderType::None) {
        return false;
    }
    if (terrain != TerrainType::Mountain) {
        return true;
    }
    return aoc::sim::isMountainMetal(goodId) && hasOpenLandNeighbor(grid, tile);
}

/// Draw weight of the stretch of country the tile lies in, the same east and west of the seam.
float provinceRichness(const HexGrid& grid, int32_t tile, uint64_t seed) {
    const int32_t row  = tile / grid.width();
    const float col    = static_cast<float>(tile % grid.width()) + (row % 2 != 0 ? 0.5f : 0.0f);
    const float around = TWO_PI * col / static_cast<float>(grid.width());
    const float radius = static_cast<float>(grid.width()) / (TWO_PI * PROVINCE_TILES);
    const float noise  = smoothHashNoise3(
        NOISE_OFFSET + radius * std::cos(around), NOISE_OFFSET + radius * std::sin(around),
        NOISE_OFFSET + static_cast<float>(row) / PROVINCE_TILES, seed);
    return lerp(RICHNESS_FLOOR, 1.0f, smoothstep(noise));
}

/// Draws the good's quota among the free tiles that fit its model; returns the tiles filled.
int32_t placeGood(HexGrid& grid, const std::vector<OreSettings>& settings,
                  const DepositModel& model, int32_t landTiles, uint64_t seed) {
    const uint64_t goodSeed = mixSeed(seed ^ model.good);
    aoc::Random dice(goodSeed);
    std::vector<Draw> draws;
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        const float score = scoreOf(model, settings[static_cast<std::size_t>(tile)]);
        if (score < MIN_SCORE || !isFree(grid, tile, model.good)) {
            continue;
        }
        const float weight = score * score * provinceRichness(grid, tile, goodSeed);
        draws.push_back(Draw{-std::log(std::max(dice.nextFloat(), MIN_DRAW)) / weight, tile});
    }
    const std::size_t quota = static_cast<std::size_t>(
        std::lround(model.perThousandLand * static_cast<float>(landTiles) / PER_THOUSAND));
    const std::size_t taken = std::min(quota, draws.size());
    std::partial_sort(draws.begin(), draws.begin() + static_cast<std::ptrdiff_t>(taken),
                      draws.end(), [](const Draw& first, const Draw& second) {
                          return first.key != second.key ? first.key < second.key
                                                         : first.tile < second.tile;
                      });
    for (std::size_t index = 0; index < taken; ++index) {
        grid.setResource(draws[index].tile, ResourceId{model.good});
        grid.setReserves(draws[index].tile, aoc::sim::defaultReserves(model.good));
    }
    return static_cast<int32_t>(taken);
}

} // namespace

OreSettings crustSettings(const TileGeology& geology, std::size_t tile) {
    const float endowed    = ramp(geology.arcSpanMy[tile], ARC_MIN_SPAN_MY, ARC_FULL_SPAN_MY);
    const float worn       = ramp(geology.arcAgeMy[tile], ARC_YOUNG_MY, ARC_OLD_MY);
    const float arcKept    = beltRemaining(geology.arcAgeMy[tile]);
    const float sutureKept = beltRemaining(geology.orogenyAgeMy[tile]);
    const float lastStirMy =
        std::min({geology.arcAgeMy[tile], geology.orogenyAgeMy[tile], geology.riftAgeMy[tile]});
    const float ancient = ramp(geology.crustAgeMy[tile], CRATON_YOUNGEST_MY, CRATON_FULL_MY);
    const float rift    = 1.0f - ramp(geology.riftAgeMy[tile], RIFT_FRESH_MY, RIFT_GONE_MY);
    const float plume   = 1.0f - ramp(geology.plumeAgeMy[tile], PLUME_FRESH_MY, PLUME_GONE_MY);
    const float basin   = ramp(geology.sedimentM[tile], BASIN_MIN_M, BASIN_FULL_M);
    const float craton  = ancient * ramp(lastStirMy, QUIET_FROM_MY, QUIET_FULL_MY) * (1.0f - basin);
    const float latitudeDeg =
        std::asin(std::min(1.0f, std::abs(geology.strataLatitudeSin[tile]))) * RAD_TO_DEG;
    OreSettings settings;
    settings.set(OreSetting::YoungArc, endowed * (1.0f - worn));
    settings.set(OreSetting::OldArc, endowed * worn * arcKept);
    settings.set(OreSetting::Suture,
                 sutureKept * ramp(geology.stackedKm[tile], SUTURE_MIN_KM, SUTURE_FULL_KM));
    settings.set(OreSetting::Craton, craton);
    settings.set(OreSetting::RiftedMargin, rift);
    settings.set(OreSetting::PlumeTrack, plume);
    settings.set(OreSetting::Kimberlite, craton * plume);
    settings.set(OreSetting::Basin, basin);
    settings.set(OreSetting::RiftBasin, basin * rift);
    settings.set(OreSetting::CratonBasin, basin * ancient);
    settings.set(OreSetting::ArcBasin, basin * endowed);
    settings.set(OreSetting::CoalSwamp, basin * std::max(within(EQUATOR_RAIN, latitudeDeg),
                                                         within(TEMPERATE_RAIN, latitudeDeg)));
    settings.set(OreSetting::Evaporite, basin * within(SUBTROPIC_DRY, latitudeDeg));
    settings.set(OreSetting::WarmShelf, basin * within(WARM_SEAS, latitudeDeg));
    return settings;
}

float depositScore(uint16_t goodId, const OreSettings& settings) {
    const DepositModel* model = modelOf(goodId);
    return model == nullptr ? 0.0f : scoreOf(*model, settings);
}

float depositQuotaPerThousand(uint16_t goodId) {
    const DepositModel* model = modelOf(goodId);
    return model == nullptr ? 0.0f : model->perThousandLand;
}

int32_t placeMineralDeposits(HexGrid& grid, const TileGeology& geology, aoc::Random& rng) {
    assert(geology.crustAgeMy.size() == static_cast<std::size_t>(grid.tileCount()));
    const std::vector<OreSettings> settings = allSettings(grid, geology);
    int32_t landTiles                       = 0;
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        landTiles += isWater(grid.terrain(tile)) ? 0 : 1;
    }
    const uint64_t seed = rng.next();
    int32_t placed      = 0;
    for (const DepositModel& model : MODELS) {
        placed += placeGood(grid, settings, model, landTiles, seed);
    }
    return placed;
}

} // namespace aoc::map::gen
