/**
 * @file TectonicState.cpp
 * @brief Crust and plate bookkeeping shared by every pass of the plate simulation.
 */

#include "aoc/map/gen/tectonics/TectonicState.hpp"

#include <algorithm>

namespace aoc::map::gen::tectonics {

namespace {

constexpr uint64_t RNG_TAG  = 0x54454354ULL; // "TECT"
constexpr float CAP_MARGIN  = 0.02f;         // slack for points off a cell centre
constexpr float FULL_SPHERE = -1.0f;

void resetPlate(TectonicState& state, std::size_t index) {
    Plate fresh{};
    fresh.crustAt.assign(state.grid.cellCount(), NO_CRUST);
    fresh.alive         = true;
    state.plates[index] = std::move(fresh);
    for (std::size_t other = 0; other < MAX_PLATES; ++other) {
        state.oceanPolarity[index * MAX_PLATES + other] = 0;
        state.oceanPolarity[other * MAX_PLATES + index] = 0;
    }
}

} // namespace

TectonicState::TectonicState(const TectonicConfig& tectonicConfig)
    : config(tectonicConfig), grid(tectonicConfig.faceResolution),
      rng(tectonicConfig.seed ^ RNG_TAG) {
    const std::size_t cellCount = this->grid.cellCount();
    this->coverPlate.assign(cellCount, static_cast<int16_t>(NO_PLATE));
    this->coverCrust.assign(cellCount, NO_CRUST);
    this->stamp.assign(cellCount, 0);
    this->polarityMy.fill(NEVER_MY);
    this->cellKm = this->grid.cellAngle() * PLANET_RADIUS_KM;
}

uint32_t createCrust(TectonicState& state, int32_t plate, uint32_t cell, const Crust& prototype) {
    uint32_t id = 0;
    if (state.freeCrust.empty()) {
        id = static_cast<uint32_t>(state.crust.size());
        state.crust.push_back(prototype);
    } else {
        id = state.freeCrust.back();
        state.freeCrust.pop_back();
        state.crust[id] = prototype;
    }
    Crust& created                                              = state.crust[id];
    created.plate                                               = static_cast<int16_t>(plate);
    created.cell                                                = cell;
    state.plates[static_cast<std::size_t>(plate)].crustAt[cell] = id;
    return id;
}

void destroyCrust(TectonicState& state, uint32_t id) {
    Crust& dead                                                           = state.crust[id];
    state.plates[static_cast<std::size_t>(dead.plate)].crustAt[dead.cell] = NO_CRUST;
    dead.type                                                             = CrustType::Dead;
    state.freeCrust.push_back(id);
}

uint32_t nextStamp(TectonicState& state) {
    ++state.stampValue;
    if (state.stampValue == 0) {
        std::fill(state.stamp.begin(), state.stamp.end(), 0u);
        state.stampValue = 1;
    }
    return state.stampValue;
}

int32_t allocatePlate(TectonicState& state) {
    for (std::size_t index = 0; index < state.plates.size(); ++index) {
        if (!state.plates[index].alive) {
            resetPlate(state, index);
            return static_cast<int32_t>(index);
        }
    }
    if (state.plates.size() >= MAX_PLATES) {
        return NO_PLATE;
    }
    state.plates.emplace_back();
    resetPlate(state, state.plates.size() - 1);
    return static_cast<int32_t>(state.plates.size() - 1);
}

void refreshPlateSummaries(TectonicState& state) {
    std::vector<Vec3> sums(state.plates.size(), Vec3{0.0f, 0.0f, 0.0f});
    for (Plate& plate : state.plates) {
        plate.cells            = 0;
        plate.continentalCells = 0;
        plate.capCos           = 1.0f;
    }
    for (const Crust& piece : state.crust) {
        if (piece.type == CrustType::Dead) {
            continue;
        }
        const std::size_t index = static_cast<std::size_t>(piece.plate);
        Plate& plate            = state.plates[index];
        ++plate.cells;
        plate.continentalCells += (piece.type == CrustType::Continental) ? 1u : 0u;
        sums[index] = add(sums[index], state.grid.center(piece.cell));
    }
    for (std::size_t index = 0; index < state.plates.size(); ++index) {
        Plate& plate   = state.plates[index];
        plate.alive    = plate.cells > 0;
        plate.centroid = normalized(sums[index]);
    }
    for (const Crust& piece : state.crust) {
        if (piece.type == CrustType::Dead) {
            continue;
        }
        Plate& plate = state.plates[static_cast<std::size_t>(piece.plate)];
        plate.capCos = std::min(plate.capCos, dot(plate.centroid, state.grid.center(piece.cell)));
    }
    for (Plate& plate : state.plates) {
        plate.capCos = std::max(FULL_SPHERE, plate.capCos - CAP_MARGIN);
    }
}

} // namespace aoc::map::gen::tectonics
