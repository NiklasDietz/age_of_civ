/**
 * @file SurfaceProcesses.cpp
 * @brief Erosion with deposition, lower-crust flow, plume volcanism, the sea-level solve and the
 * shoreline the run ends on.
 */

#include "aoc/map/gen/tectonics/SurfaceProcesses.hpp"

#include "aoc/map/gen/tectonics/LatticeTools.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <functional>
#include <queue>

namespace aoc::map::gen::tectonics {

namespace {

constexpr float BASE_LEVEL_M         = 60.0f;   // land at the coast below this no longer erodes
constexpr float GRADE_M_PER_STEP     = 14.0f;   // rise of a river bed per lattice step inland
constexpr uint8_t GRADE_REACH_STEPS  = 60;      // rivers longer than this add no more height
constexpr float EROSION_KM_PER_M_MY  = 7.2e-5f; // thickness lost per metre of height per My
constexpr float GENTLE_SHARE         = 0.02f;   // share of that rate flat ground keeps
constexpr float STEEP_DROP_M         = 3000.0f; // drop to a neighbour that adds the full rate
constexpr float DEPOSIT_SHARE        = 0.5f;    // eroded rock kept on lower neighbours
constexpr float KM_TO_M              = 1000.0f;
constexpr float MIN_CONTINENTAL_KM   = 8.0f;
constexpr float ROOT_FLOW_PER_MY     = 0.0015f;
constexpr float HOT_ROOT_FLOW_PER_MY = 0.03f;
constexpr float HOT_ROOT_KM          = 62.0f; // thicker roots flow readily

constexpr float RUNOFF_PERIOD_MY     = 10.0f; // how often river sediment is laid down offshore
constexpr uint8_t RUNOFF_REACH_CELLS = 2;     // how far from dry land it settles, about 115 km
constexpr float WAVE_BASE_M          = 60.0f; // drowned continental crust fills up to this depth
constexpr float BASIN_WALL_CELLS     = 5.0f;  // cells from oceanic crust that wall a basin off
constexpr float BASIN_FILL_M         = 20.0f; // a walled-off basin fills this far above the sea
constexpr float SHORE_GRADE_M        = 30.0f; // a cell further inland floods only this much lower

constexpr float MAX_FILL_KM = 4.0f; // thickest layer one period lays on a cell

constexpr float MAX_DRY_SHARE = 0.71f; // of the continental crust, the most that may be land

constexpr float PLUME_RATE_M_PER_MY     = 3000.0f;
constexpr float OCEAN_EDIFICE_MAX_M     = 6000.0f;
constexpr float CONTINENT_EDIFICE_MAX_M = 800.0f;
constexpr float EDIFICE_DECAY_M_PER_MY  = 120.0f;

constexpr float HISTOGRAM_FLOOR_M    = -8000.0f;
constexpr float HISTOGRAM_BIN_M      = 10.0f;
constexpr std::size_t HISTOGRAM_BINS = 1700;

float heightAboveSea(const TectonicState& state, const Crust& piece) {
    return crustElevationM(piece, state.timeMy) - state.seaLevelM;
}

/// Lattice steps along the world surface from the nearest cell whose top crust id `isSource`
/// accepts, per crust id; zero for crust out of sight.
template <typename SourceTest>
std::vector<uint8_t> stepsPerCrust(const TectonicState& state, SourceTest isSource) {
    std::vector<uint32_t> sources;
    for (std::size_t worldCell = 0; worldCell < state.coverCrust.size(); ++worldCell) {
        if (isSource(state.coverCrust[worldCell])) {
            sources.push_back(static_cast<uint32_t>(worldCell));
        }
    }
    const std::vector<uint8_t> steps = stepsFrom(state.grid, sources, GRADE_REACH_STEPS);
    std::vector<uint8_t> perCrust(state.crust.size(), 0);
    for (std::size_t worldCell = 0; worldCell < state.coverCrust.size(); ++worldCell) {
        if (state.coverCrust[worldCell] != NO_CRUST) {
            perCrust[state.coverCrust[worldCell]] = steps[worldCell];
        }
    }
    return perCrust;
}

std::vector<uint8_t> stepsFromSea(const TectonicState& state) {
    return stepsPerCrust(state, [&state](uint32_t id) {
        return id == NO_CRUST || state.crust[id].type == CrustType::Dead ||
               heightAboveSea(state, state.crust[id]) < 0.0f;
    });
}

/// Erosion, deposition and root flow for one continental cell, written to `change` in km.
/// @param seaSteps Lattice steps of the cell from the sea; rivers cannot cut below their grade.
void reshapeCell(TectonicState& state, uint32_t id, float stepMy, uint8_t seaSteps,
                 std::vector<float>& change) {
    Crust& piece         = state.crust[id];
    Plate& plate         = state.plates[static_cast<std::size_t>(piece.plate)];
    const float aboveSea = heightAboveSea(state, piece);
    float dropM          = 0.0f; // how far the cell stands above its lowest neighbour
    std::array<uint32_t, SphereGrid::NEIGHBOR_COUNT> lower{};
    std::size_t lowerCount = 0;
    for (const uint32_t neighbor : state.grid.neighbors(piece.cell)) {
        const uint32_t otherId = plate.crustAt[neighbor];
        if (otherId == NO_CRUST) {
            continue;
        }
        const Crust& other = state.crust[otherId];
        if (other.type != CrustType::Continental) {
            dropM = std::max(dropM, aboveSea);
            continue;
        }
        const bool hot = std::max(piece.thicknessKm, other.thicknessKm) > HOT_ROOT_KM;
        change[id] += (hot ? HOT_ROOT_FLOW_PER_MY : ROOT_FLOW_PER_MY) * stepMy *
                      (other.thicknessKm - piece.thicknessKm);
        dropM = std::max(dropM, (piece.thicknessKm - other.thicknessKm) * ISOSTASY_M_PER_KM);
        if (other.thicknessKm < piece.thicknessKm) {
            lower[lowerCount++] = otherId;
        }
    }
    const float grade  = BASE_LEVEL_M + GRADE_M_PER_STEP * static_cast<float>(seaSteps);
    const float height = aboveSea - grade;
    const float loss   = height <= 0.0f ? 0.0f
                                        : height * EROSION_KM_PER_M_MY * stepMy *
                                              (GENTLE_SHARE + dropM / STEEP_DROP_M);
    change[id] -= loss;
    piece.sedimentM = std::max(0.0f, piece.sedimentM - loss * KM_TO_M);
    plate.runoffKm += lowerCount > 0 ? loss * (1.0f - DEPOSIT_SHARE) : loss;
    for (std::size_t index = 0; index < lowerCount; ++index) {
        const float share = loss * DEPOSIT_SHARE / static_cast<float>(lowerCount);
        change[lower[index]] += share;
        state.crust[lower[index]].sedimentM += share * KM_TO_M;
    }
}

bool isDrownedContinent(const TectonicState& state, const Plate& plate, std::size_t cell) {
    return isContinentalAt(state, plate, cell) &&
           heightAboveSea(state, state.crust[plate.crustAt[cell]]) < 0.0f;
}

/// The drowned continental cells of a plate, grouped by their lattice steps from its dry land.
std::array<std::vector<uint32_t>, RUNOFF_REACH_CELLS> drownedRings(const TectonicState& state,
                                                                   const Plate& plate) {
    std::vector<uint32_t> dry;
    for (std::size_t cell = 0; cell < plate.crustAt.size(); ++cell) {
        if (isContinentalAt(state, plate, cell) && !isDrownedContinent(state, plate, cell)) {
            dry.push_back(static_cast<uint32_t>(cell));
        }
    }
    const std::vector<uint8_t> steps = stepsFrom(state.grid, dry, RUNOFF_REACH_CELLS + 1);
    std::array<std::vector<uint32_t>, RUNOFF_REACH_CELLS> rings;
    for (std::size_t cell = 0; cell < steps.size(); ++cell) {
        if (steps[cell] >= 1 && steps[cell] <= RUNOFF_REACH_CELLS &&
            isDrownedContinent(state, plate, cell)) {
            rings[steps[cell] - 1u].push_back(static_cast<uint32_t>(cell));
        }
    }
    return rings;
}

/// Lays a plate's river sediment on its drowned continental crust, nearest the shore first.
void fillDrownedCrust(TectonicState& state, Plate& plate) {
    const std::array<std::vector<uint32_t>, RUNOFF_REACH_CELLS> rings = drownedRings(state, plate);
    std::vector<float> roomKm;
    for (const std::vector<uint32_t>& ring : rings) {
        roomKm.clear();
        float needKm = 0.0f;
        for (const uint32_t cell : ring) {
            const float height = heightAboveSea(state, state.crust[plate.crustAt[cell]]);
            roomKm.push_back(
                std::clamp((-WAVE_BASE_M - height) / ISOSTASY_M_PER_KM, 0.0f, MAX_FILL_KM));
            needKm += roomKm.back();
        }
        const float laidKm = std::min(needKm, plate.runoffKm);
        if (laidKm <= 0.0f) {
            continue;
        }
        const float share = laidKm / needKm;
        for (std::size_t index = 0; index < ring.size(); ++index) {
            Crust& piece = state.crust[plate.crustAt[ring[index]]];
            piece.thicknessKm += roomKm[index] * share;
            piece.sedimentM += roomKm[index] * share * KM_TO_M;
        }
        plate.runoffKm -= laidKm;
    }
}

bool isContinentalCover(const TectonicState& state, uint32_t id) {
    return id != NO_CRUST && state.crust[id].type == CrustType::Continental;
}

bool isWetCover(const TectonicState& state, uint32_t id) {
    return id == NO_CRUST || state.crust[id].type == CrustType::Dead ||
           heightAboveSea(state, state.crust[id]) < 0.0f;
}

/// Great-circle distance in lattice cells from the nearest world cell without continental crust.
std::vector<float> cellsFromOcean(const TectonicState& state) {
    std::vector<uint32_t> ocean;
    for (std::size_t worldCell = 0; worldCell < state.coverCrust.size(); ++worldCell) {
        if (!isContinentalCover(state, state.coverCrust[worldCell])) {
            ocean.push_back(static_cast<uint32_t>(worldCell));
        }
    }
    std::vector<float> cells   = anglesFrom(state.grid, ocean);
    const float cellsPerRadian = PLANET_RADIUS_KM / state.cellKm;
    for (float& value : cells) {
        value *= cellsPerRadian;
    }
    return cells;
}

/// Marks the world cells of the largest body of connected water.
std::vector<uint8_t> worldOceanMask(const TectonicState& state) {
    std::vector<uint8_t> wet(state.coverCrust.size(), 0);
    for (std::size_t worldCell = 0; worldCell < wet.size(); ++worldCell) {
        wet[worldCell] = isWetCover(state, state.coverCrust[worldCell]) ? 1 : 0;
    }
    const ComponentLabels bodies = labelComponents(state.grid, wet);
    if (bodies.size.empty()) {
        return wet;
    }
    const int32_t ocean = static_cast<int32_t>(
        std::max_element(bodies.size.begin(), bodies.size.end()) - bodies.size.begin());
    for (std::size_t worldCell = 0; worldCell < wet.size(); ++worldCell) {
        wet[worldCell] = bodies.label[worldCell] == ocean ? 1 : 0;
    }
    return wet;
}

/// What the end of the run reshapes, per world cell.
struct ShoreView {
    std::vector<float> fromOcean; ///< Cells from the nearest crust that is not continental.
    std::vector<uint8_t> inOcean; ///< Whether the cell's water joins the world ocean.
};

/// Drowned continental crust far inland or cut off from the world ocean by land.
bool isWalledBasin(const TectonicState& state, const ShoreView& view, std::size_t worldCell) {
    const uint32_t id = state.coverCrust[worldCell];
    return isContinentalCover(state, id) && heightAboveSea(state, state.crust[id]) < 0.0f &&
           (view.fromOcean[worldCell] >= BASIN_WALL_CELLS || view.inOcean[worldCell] == 0);
}

/// Fills every plate's walled basins to their grade above the sea, in proportion when the plate's
/// river sediment falls short, and returns the share of the sphere that came dry.
float fillWalledBasins(TectonicState& state, const ShoreView& view) {
    std::vector<std::vector<uint32_t>> basins(state.plates.size());
    std::vector<float> roomKm(state.crust.size(), 0.0f);
    std::vector<float> needKm(state.plates.size(), 0.0f);
    for (std::size_t worldCell = 0; worldCell < state.coverCrust.size(); ++worldCell) {
        const uint32_t id = state.coverCrust[worldCell];
        if (!isWalledBasin(state, view, worldCell) || roomKm[id] > 0.0f) {
            continue;
        }
        const float inland      = std::max(0.0f, view.fromOcean[worldCell] - BASIN_WALL_CELLS);
        const float targetM     = BASIN_FILL_M + GRADE_M_PER_STEP * inland;
        const std::size_t plate = static_cast<std::size_t>(state.crust[id].plate);
        roomKm[id] = (targetM - heightAboveSea(state, state.crust[id])) / ISOSTASY_M_PER_KM;
        basins[plate].push_back(id);
        needKm[plate] += roomKm[id];
    }
    for (std::size_t plate = 0; plate < state.plates.size(); ++plate) {
        const float laidKm = std::min(needKm[plate], state.plates[plate].runoffKm);
        const float share  = laidKm > 0.0f ? laidKm / needKm[plate] : 0.0f;
        for (const uint32_t id : basins[plate]) {
            state.crust[id].thicknessKm += roomKm[id] * share;
            state.crust[id].sedimentM += roomKm[id] * share * KM_TO_M;
        }
        state.plates[plate].runoffKm -= laidKm;
    }
    float dry = 0.0f;
    for (std::size_t worldCell = 0; worldCell < state.coverCrust.size(); ++worldCell) {
        const uint32_t id = state.coverCrust[worldCell];
        const bool filled = id != NO_CRUST && roomKm[id] > 0.0f;
        dry += filled && heightAboveSea(state, state.crust[id]) >= 0.0f
                   ? state.grid.areaFraction(worldCell)
                   : 0.0f;
    }
    return dry;
}

/// Lets the world ocean flood the lowest coastal land it reaches, nearest first, down to wave base
/// until `area` of the sphere has gone under.
void transgress(TectonicState& state, const ShoreView& view, float area) {
    struct Shore {
        float key     = 0.0f;
        uint32_t cell = 0;
        [[nodiscard]] bool operator>(const Shore& other) const { return this->key > other.key; }
    };
    std::priority_queue<Shore, std::vector<Shore>, std::greater<Shore>> shore;
    std::vector<uint8_t> offered(state.coverCrust.size(), 0);
    const auto offer = [&](uint32_t worldCell) {
        const uint32_t id = state.coverCrust[worldCell];
        if (offered[worldCell] != 0 || !isContinentalCover(state, id) ||
            view.fromOcean[worldCell] >= BASIN_WALL_CELLS) {
            return;
        }
        const float height = heightAboveSea(state, state.crust[id]);
        if (height >= 0.0f) {
            offered[worldCell] = 1;
            shore.push(Shore{height + SHORE_GRADE_M * view.fromOcean[worldCell], worldCell});
        }
    };
    for (std::size_t worldCell = 0; worldCell < view.inOcean.size(); ++worldCell) {
        if (view.inOcean[worldCell] == 0) {
            continue;
        }
        for (const uint32_t neighbor : state.grid.neighbors(worldCell)) {
            offer(neighbor);
        }
    }
    float drowned = 0.0f;
    while (!shore.empty() && drowned < area) {
        const uint32_t worldCell = shore.top().cell;
        shore.pop();
        Crust& piece       = state.crust[state.coverCrust[worldCell]];
        const float height = heightAboveSea(state, piece);
        piece.thicknessKm -= std::max(0.0f, height + WAVE_BASE_M) / ISOSTASY_M_PER_KM;
        drowned += state.grid.areaFraction(worldCell);
        for (const uint32_t neighbor : state.grid.neighbors(worldCell)) {
            offer(neighbor);
        }
    }
}

/// Hands the river sediment of plates that have lost their continents to the largest continent.
void gatherStrandedRunoff(TectonicState& state) {
    const std::vector<Plate>::iterator largest = std::max_element(
        state.plates.begin(), state.plates.end(), [](const Plate& left, const Plate& right) {
            return (left.alive ? left.continentalCells : 0u) <
                   (right.alive ? right.continentalCells : 0u);
        });
    for (Plate& plate : state.plates) {
        const bool stranded = !plate.alive || plate.continentalCells == 0;
        if (stranded && &plate != &*largest) {
            largest->runoffKm += plate.runoffKm;
            plate.runoffKm = 0.0f;
        }
    }
}

/// Counts the sediment laid since the last call at the place where its crust now sits.
void siteNewStrata(TectonicState& state) {
    for (Crust& piece : state.crust) {
        if (piece.type != CrustType::Continental || piece.sedimentM == piece.sitedM) {
            continue;
        }
        if (piece.sedimentM < piece.sitedM) {
            piece.strataSite = scale(piece.strataSite, piece.sedimentM / piece.sitedM);
        } else {
            const Plate& plate = state.plates[static_cast<std::size_t>(piece.plate)];
            const Vec3 place   = rotate(plate.worldFromPlate, state.grid.center(piece.cell));
            piece.strataSite = add(piece.strataSite, scale(place, piece.sedimentM - piece.sitedM));
        }
        piece.sitedM = piece.sedimentM;
    }
}

} // namespace

void erodeAndDeposit(TectonicState& state, float stepMy) {
    std::vector<float> change(state.crust.size(), 0.0f);
    const std::vector<uint8_t> seaSteps = stepsFromSea(state);
    for (std::size_t id = 0; id < state.crust.size(); ++id) {
        Crust& piece = state.crust[id];
        if (piece.type == CrustType::Dead) {
            continue;
        }
        piece.edificeM = std::max(0.0f, piece.edificeM - EDIFICE_DECAY_M_PER_MY * stepMy);
        if (piece.type == CrustType::Continental) {
            reshapeCell(state, static_cast<uint32_t>(id), stepMy, seaSteps[id], change);
        }
    }
    for (std::size_t id = 0; id < state.crust.size(); ++id) {
        Crust& piece = state.crust[id];
        if (piece.type != CrustType::Continental) {
            continue;
        }
        assert(std::isfinite(change[id]));
        const float wanted = std::max(MIN_CONTINENTAL_KM, piece.thicknessKm + change[id]);
        piece.thicknessKm  = std::min(wanted, MAX_CONTINENTAL_KM);
        state.plates[static_cast<std::size_t>(piece.plate)].runoffKm += wanted - piece.thicknessKm;
    }
    gatherStrandedRunoff(state);
    const bool due = std::floor(state.timeMy / RUNOFF_PERIOD_MY) !=
                     std::floor((state.timeMy - stepMy) / RUNOFF_PERIOD_MY);
    if (!due) {
        return;
    }
    for (Plate& plate : state.plates) {
        if (plate.alive && plate.runoffKm > 0.0f) {
            fillDrownedCrust(state, plate);
        }
    }
    siteNewStrata(state);
}

void settleShoreline(TectonicState& state) {
    const ShoreView view{cellsFromOcean(state), worldOceanMask(state)};
    const float raised = fillWalledBasins(state, view);
    transgress(state, view, raised);
    siteNewStrata(state);
}

void applyPlumes(TectonicState& state, float stepMy) {
    for (const Vec3& plume : state.plumes) {
        const uint32_t id = state.coverCrust[state.grid.cellOf(plume)];
        if (id == NO_CRUST || state.crust[id].type == CrustType::Dead) {
            continue;
        }
        Crust& piece = state.crust[id];
        const float cap =
            piece.type == CrustType::Continental ? CONTINENT_EDIFICE_MAX_M : OCEAN_EDIFICE_MAX_M;
        piece.edificeM = std::min(cap, piece.edificeM + PLUME_RATE_M_PER_MY * stepMy);
        piece.plumeMy  = state.timeMy;
    }
}

void updateSeaLevel(TectonicState& state) {
    std::array<float, HISTOGRAM_BINS> area{};
    const float top   = static_cast<float>(HISTOGRAM_BINS - 1);
    float continental = 0.0f;
    for (std::size_t worldCell = 0; worldCell < state.coverCrust.size(); ++worldCell) {
        const uint32_t id = state.coverCrust[worldCell];
        if (id == NO_CRUST || state.crust[id].type == CrustType::Dead) {
            area[0] += state.grid.areaFraction(worldCell);
            continue;
        }
        const float height = crustElevationM(state.crust[id], state.timeMy);
        const float bin    = std::clamp((height - HISTOGRAM_FLOOR_M) / HISTOGRAM_BIN_M, 0.0f, top);
        area[static_cast<std::size_t>(bin)] += state.grid.areaFraction(worldCell);
        continental += state.crust[id].type == CrustType::Continental
                           ? state.grid.areaFraction(worldCell)
                           : 0.0f;
    }
    const float wanted = std::min(state.config.landFraction, MAX_DRY_SHARE * continental);
    float dry          = 0.0f;
    for (std::size_t bin = HISTOGRAM_BINS; bin-- > 0;) {
        dry += area[bin];
        if (dry >= wanted) {
            state.seaLevelM = HISTOGRAM_FLOOR_M + static_cast<float>(bin) * HISTOGRAM_BIN_M;
            return;
        }
    }
    state.seaLevelM = HISTOGRAM_FLOOR_M;
}

} // namespace aoc::map::gen::tectonics
