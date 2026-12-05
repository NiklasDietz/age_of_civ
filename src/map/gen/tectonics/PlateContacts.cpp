/**
 * @file PlateContacts.cpp
 * @brief Overlap and gap handling between plates: subduction, continental stacking, ridge growth.
 */

#include "aoc/map/gen/tectonics/PlateContacts.hpp"

#include <algorithm>
#include <array>

namespace aoc::map::gen::tectonics {

namespace {

constexpr float POLARITY_MEMORY_MY = 12.0f; // an idle ocean-ocean trench forgets which side sank
constexpr float STRETCHED_THICKNESS_KM = 16.0f; // crust left where a rift pulled a margin thin

/// One plate's crust found over a world cell.
struct Cover {
    int32_t plate  = NO_PLATE;
    uint32_t cell  = 0;
    uint32_t crust = NO_CRUST;
};

struct PlateView {
    Rotation worldFromPlate{};
    Vec3 capCenter{1.0f, 0.0f, 0.0f};
    float capCos = 1.0f;
    bool alive   = false;
};

std::vector<PlateView> plateViews(const TectonicState& state) {
    std::vector<PlateView> views;
    views.reserve(state.plates.size());
    for (const Plate& plate : state.plates) {
        views.push_back(PlateView{plate.worldFromPlate,
                                  rotate(plate.worldFromPlate, plate.centroid), plate.capCos,
                                  plate.alive});
    }
    return views;
}

/// For two sinkable covers: whether `first` overrides `second`; the younger side wins a new trench.
bool firstOceanOnTop(TectonicState& state, const Cover& first, const Cover& second) {
    const std::size_t forward =
        static_cast<std::size_t>(first.plate) * MAX_PLATES + static_cast<std::size_t>(second.plate);
    const std::size_t backward =
        static_cast<std::size_t>(second.plate) * MAX_PLATES + static_cast<std::size_t>(first.plate);
    const bool stale = state.timeMy - state.polarityMy[forward] > POLARITY_MEMORY_MY;
    if (state.oceanPolarity[forward] == 0 || stale) {
        const bool firstYounger =
            state.crust[first.crust].birthMy >= state.crust[second.crust].birthMy;
        state.oceanPolarity[forward]  = firstYounger ? int8_t{1} : int8_t{-1};
        state.oceanPolarity[backward] = firstYounger ? int8_t{-1} : int8_t{1};
    }
    state.polarityMy[forward]  = state.timeMy;
    state.polarityMy[backward] = state.timeMy;
    return state.oceanPolarity[forward] > 0;
}

/// Share of the closing speed at `position` that comes from the overriding plate's own advance.
float advanceShare(const Plate& overriding, const Plate& sinking, const Vec3& position) {
    constexpr float MIN_SQUARED_RATE = 1.0e-12f;
    const Vec3 advance               = cross(overriding.omega, position);
    const Vec3 closing               = subtract(cross(sinking.omega, position), advance);
    const float squaredRate          = dot(closing, closing);
    if (squaredRate < MIN_SQUARED_RATE) {
        return 0.0f;
    }
    return std::clamp(-dot(advance, closing) / squaredRate, 0.0f, 1.0f);
}

void subduct(TectonicState& state, StepEvents& events, std::size_t worldCell, const Cover& upper,
             const Cover& lower) {
    Plate& slab          = state.plates[static_cast<std::size_t>(lower.plate)];
    const Vec3& position = state.grid.center(worldCell);
    const float squeeze =
        advanceShare(state.plates[static_cast<std::size_t>(upper.plate)], slab, position);
    events.fronts[static_cast<std::size_t>(upper.plate)].push_back(
        StepEvents::Front{upper.cell, squeeze});
    const Vec3 centroid = rotate(slab.worldFromPlate, slab.centroid);
    slab.stepSlab       = add(slab.stepSlab, cross(position, tangentAwayFrom(position, centroid)));
    destroyCrust(state, lower.crust);
}

/// Two buoyant covers overlap: the smaller plate's crust is stacked onto the larger plate's.
Cover collide(TectonicState& state, StepEvents& events, const Cover& first, const Cover& second) {
    const bool firstOnTop = state.plates[static_cast<std::size_t>(first.plate)].continentalCells >=
                            state.plates[static_cast<std::size_t>(second.plate)].continentalCells;
    const Cover& upper    = firstOnTop ? first : second;
    const Cover& lower    = firstOnTop ? second : first;
    Crust& kept           = state.crust[upper.crust];
    kept.thicknessKm += state.crust[lower.crust].thicknessKm;
    kept.orogenyMy = state.timeMy;
    kept.orogeny   = OrogenyKind::Collision;
    events.hits.push_back(StepEvents::Hit{upper.plate, lower.plate, upper.cell, lower.cell});
    destroyCrust(state, lower.crust);
    return upper;
}

Cover settleOverlap(TectonicState& state, StepEvents& events, std::size_t worldCell,
                    const Cover& first, const Cover& second) {
    const bool firstFloats  = resistsSubduction(state.crust[first.crust]);
    const bool secondFloats = resistsSubduction(state.crust[second.crust]);
    if (firstFloats && secondFloats) {
        return collide(state, events, first, second);
    }
    const bool firstOnTop =
        (firstFloats != secondFloats) ? firstFloats : firstOceanOnTop(state, first, second);
    const Cover& upper = firstOnTop ? first : second;
    const Cover& lower = firstOnTop ? second : first;
    subduct(state, events, worldCell, upper, lower);
    return upper;
}

/// Clears covers whose crust died later in the same pass and flags those cells to stay empty.
std::vector<uint8_t> dropDeadCovers(TectonicState& state) {
    std::vector<uint8_t> ghost(state.coverCrust.size(), 0);
    for (std::size_t worldCell = 0; worldCell < ghost.size(); ++worldCell) {
        const uint32_t id = state.coverCrust[worldCell];
        if (id != NO_CRUST && state.crust[id].type == CrustType::Dead) {
            state.coverCrust[worldCell] = NO_CRUST;
            state.coverPlate[worldCell] = static_cast<int16_t>(NO_PLATE);
            ghost[worldCell]            = 1;
        }
    }
    return ghost;
}

/// Gives every gap cell that touches a plate to that plate and returns those cells.
std::vector<uint32_t> claimGapEdges(TectonicState& state, const std::vector<uint8_t>& ghost) {
    std::vector<uint32_t> claimed;
    std::vector<int16_t> owner;
    for (std::size_t worldCell = 0; worldCell < ghost.size(); ++worldCell) {
        if (state.coverPlate[worldCell] != NO_PLATE || ghost[worldCell] != 0) {
            continue;
        }
        for (const uint32_t neighbor : state.grid.neighbors(worldCell)) {
            if (state.coverPlate[neighbor] != NO_PLATE) {
                claimed.push_back(static_cast<uint32_t>(worldCell));
                owner.push_back(state.coverPlate[neighbor]);
                break;
            }
        }
    }
    for (std::size_t index = 0; index < claimed.size(); ++index) {
        state.coverPlate[claimed[index]] = owner[index];
    }
    return claimed;
}

/// Whether new crust at `cell` continues a margin that the plate's last rift is still stretching.
bool stretchesMargin(const TectonicState& state, const Plate& plate, uint32_t cell) {
    if (plate.stretchKm < STRETCHED_THICKNESS_KM) {
        return false;
    }
    const std::array<uint32_t, SphereGrid::NEIGHBOR_COUNT>& around = state.grid.neighbors(cell);
    return std::any_of(around.begin(), around.end(),
                       [&](uint32_t neighbor) { return isContinentalAt(state, plate, neighbor); });
}

/// Puts new crust under a claimed gap cell: stretched margin beside a fresh rift, else sea floor.
void spreadRidge(TectonicState& state, uint32_t worldCell) {
    const int32_t index  = state.coverPlate[worldCell];
    Plate& plate         = state.plates[static_cast<std::size_t>(index)];
    const Vec3& position = state.grid.center(worldCell);
    const uint32_t cell =
        static_cast<uint32_t>(state.grid.cellOf(rotateInverse(plate.worldFromPlate, position)));
    if (plate.crustAt[cell] == NO_CRUST) {
        const bool stretched = stretchesMargin(state, plate, cell);
        Crust fresh{};
        fresh.type        = stretched ? CrustType::Continental : CrustType::Oceanic;
        fresh.thicknessKm = stretched ? STRETCHED_THICKNESS_KM : OCEANIC_THICKNESS_KM;
        fresh.birthMy     = state.timeMy;
        fresh.riftMy      = stretched ? state.timeMy : NEVER_MY;
        plate.stretchKm -= stretched ? STRETCHED_THICKNESS_KM : 0.0f;
        createCrust(state, index, cell, fresh);
    }
    state.coverCrust[worldCell] = plate.crustAt[cell];
}

} // namespace

void resolveContacts(TectonicState& state, StepEvents& events) {
    const std::vector<PlateView> views = plateViews(state);
    for (std::size_t worldCell = 0; worldCell < state.grid.cellCount(); ++worldCell) {
        const Vec3& position = state.grid.center(worldCell);
        Cover top{};
        for (std::size_t index = 0; index < views.size(); ++index) {
            const PlateView& view = views[index];
            if (!view.alive || dot(position, view.capCenter) < view.capCos) {
                continue;
            }
            const uint32_t cell = static_cast<uint32_t>(
                state.grid.cellOf(rotateInverse(view.worldFromPlate, position)));
            const uint32_t id = state.plates[index].crustAt[cell];
            if (id == NO_CRUST) {
                continue;
            }
            const Cover found{static_cast<int32_t>(index), cell, id};
            top = (top.plate == NO_PLATE) ? found
                                          : settleOverlap(state, events, worldCell, top, found);
        }
        state.coverPlate[worldCell] = static_cast<int16_t>(top.plate);
        state.coverCrust[worldCell] = top.crust;
    }
}

void fillGaps(TectonicState& state) {
    const std::vector<uint8_t> ghost = dropDeadCovers(state);
    std::vector<uint32_t> frontier   = claimGapEdges(state, ghost);
    std::vector<uint32_t> next;
    while (!frontier.empty()) {
        next.clear();
        for (const uint32_t worldCell : frontier) {
            spreadRidge(state, worldCell);
            for (const uint32_t neighbor : state.grid.neighbors(worldCell)) {
                if (state.coverPlate[neighbor] == NO_PLATE && ghost[neighbor] == 0) {
                    state.coverPlate[neighbor] = state.coverPlate[worldCell];
                    next.push_back(neighbor);
                }
            }
        }
        frontier.swap(next);
    }
}

} // namespace aoc::map::gen::tectonics
