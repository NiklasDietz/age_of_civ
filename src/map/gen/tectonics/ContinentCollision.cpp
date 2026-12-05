/**
 * @file ContinentCollision.cpp
 * @brief Collision bookkeeping and the hand-over of a continent from one plate's lattice to
 * another.
 */

#include "aoc/map/gen/tectonics/ContinentCollision.hpp"

#include <algorithm>
#include <optional>

namespace aoc::map::gen::tectonics {

namespace {

constexpr float CONTINENT_EXTRA_MASS = 3.0f;

constexpr int32_t SPILL_VISIT_LIMIT       = 4096;
constexpr std::size_t SMALL_TERRANE_CELLS = 500; // docks on contact, no drawn-out collision
constexpr float DOCK_DELAY_MY             = 36.0f;
constexpr float FORGET_MY                 = 10.0f; // contact lost this long ends the collision
constexpr float DAMPING_MY                = 14.0f; // time for colliding plates to match velocities

std::optional<uint32_t> continentalNeighbor(const TectonicState& state, int32_t plateIndex,
                                            uint32_t cell) {
    const Plate& plate = state.plates[static_cast<std::size_t>(plateIndex)];
    for (const uint32_t neighbor : state.grid.neighbors(cell)) {
        if (isContinentalAt(state, plate, neighbor)) {
            return neighbor;
        }
    }
    return std::nullopt;
}

/// Pushes thickness above the crustal ceiling outwards into a plateau of continental cells.
void spillExcess(TectonicState& state, int32_t plateIndex, uint32_t start) {
    const Plate& plate = state.plates[static_cast<std::size_t>(plateIndex)];
    std::vector<uint32_t> pending{start};
    for (int32_t visits = 0; visits < SPILL_VISIT_LIMIT && !pending.empty(); ++visits) {
        const uint32_t cell = pending.back();
        pending.pop_back();
        if (!isContinentalAt(state, plate, cell)) {
            continue;
        }
        Crust& piece       = state.crust[plate.crustAt[cell]];
        const float excess = piece.thicknessKm - MAX_CONTINENTAL_KM;
        std::vector<uint32_t> takers;
        for (const uint32_t neighbor : state.grid.neighbors(cell)) {
            if (isContinentalAt(state, plate, neighbor)) {
                takers.push_back(neighbor);
            }
        }
        if (excess <= 0.0f || takers.empty()) {
            continue;
        }
        piece.thicknessKm = MAX_CONTINENTAL_KM;
        for (const uint32_t taker : takers) {
            Crust& other = state.crust[plate.crustAt[taker]];
            other.thicknessKm += excess / static_cast<float>(takers.size());
            other.orogenyMy = state.timeMy;
            other.orogeny   = OrogenyKind::Collision;
            pending.push_back(taker);
        }
    }
}

/// Places a copy of `piece` on the target lattice; returns true when it was stacked on a continent.
bool landPiece(TectonicState& state, int32_t target, uint32_t cell, const Crust piece) {
    const uint32_t existing = state.plates[static_cast<std::size_t>(target)].crustAt[cell];
    if (existing == NO_CRUST) {
        createCrust(state, target, cell, piece);
        return false;
    }
    Crust& under = state.crust[existing];
    if (under.type != CrustType::Continental) {
        destroyCrust(state, existing);
        createCrust(state, target, cell, piece);
        return false;
    }
    under.thicknessKm += piece.thicknessKm;
    under.orogenyMy = state.timeMy;
    under.orogeny   = OrogenyKind::Collision;
    return true;
}

/// Target lattice cells the terrane lands on, with one ring around them so no hole is left.
std::vector<uint32_t> landingCells(const TectonicState& state, const Rotation& targetFromSource,
                                   const std::vector<uint32_t>& terrane) {
    std::vector<uint32_t> cells;
    cells.reserve(terrane.size() * (SphereGrid::NEIGHBOR_COUNT + 1));
    for (const uint32_t cell : terrane) {
        const uint32_t landed = static_cast<uint32_t>(
            state.grid.cellOf(rotate(targetFromSource, state.grid.center(cell))));
        cells.push_back(landed);
        for (const uint32_t neighbor : state.grid.neighbors(landed)) {
            cells.push_back(neighbor);
        }
    }
    std::sort(cells.begin(), cells.end());
    cells.erase(std::unique(cells.begin(), cells.end()), cells.end());
    return cells;
}

/// Moves the continent anchored by `collision` from its source plate onto the target plate.
void weld(TectonicState& state, const Collision& collision) {
    const std::size_t sourceIndex = static_cast<std::size_t>(collision.source);
    const std::size_t targetIndex = static_cast<std::size_t>(collision.target);
    if (!isContinentalAt(state, state.plates[sourceIndex], collision.anchorCell)) {
        return;
    }
    const uint32_t mark = nextStamp(state);
    const std::vector<uint32_t> terrane =
        continentOf(state, collision.source, collision.anchorCell, mark);
    const Rotation targetFromSource = compose(state.plates[sourceIndex].worldFromPlate,
                                              inverse(state.plates[targetIndex].worldFromPlate));
    std::vector<uint32_t> stacked;
    for (const uint32_t cell : landingCells(state, targetFromSource, terrane)) {
        const uint32_t from = static_cast<uint32_t>(
            state.grid.cellOf(rotateInverse(targetFromSource, state.grid.center(cell))));
        if (state.stamp[from] != mark) {
            continue;
        }
        const Crust piece = state.crust[state.plates[sourceIndex].crustAt[from]];
        if (landPiece(state, collision.target, cell, piece)) {
            stacked.push_back(cell);
        }
    }
    for (const uint32_t cell : terrane) {
        destroyCrust(state, state.plates[sourceIndex].crustAt[cell]);
    }
    for (const uint32_t cell : stacked) {
        spillExcess(state, collision.target, cell);
    }
    if (terrane.size() > SMALL_TERRANE_CELLS) {
        state.plates[targetIndex].lastSplitMy = state.timeMy; // a fresh suture rests before rifting
    }
}

Collision* findCollision(TectonicState& state, int32_t first, int32_t second) {
    for (Collision& collision : state.collisions) {
        const bool same = (collision.source == first && collision.target == second) ||
                          (collision.source == second && collision.target == first);
        if (same) {
            return &collision;
        }
    }
    return nullptr;
}

/// First contact of two continents: the smaller one is the source; small ones weld at once.
void openCollision(TectonicState& state, const StepEvents::Hit& hit) {
    const std::optional<uint32_t> lowerAnchor =
        continentalNeighbor(state, hit.lowerPlate, hit.lowerCell);
    if (!lowerAnchor.has_value()) {
        return;
    }
    const std::size_t upperSize =
        continentOf(state, hit.upperPlate, hit.upperCell, nextStamp(state)).size();
    const std::size_t lowerSize =
        continentOf(state, hit.lowerPlate, lowerAnchor.value(), nextStamp(state)).size();
    Collision collision{};
    const bool lowerIsSource = lowerSize <= upperSize;
    collision.source         = lowerIsSource ? hit.lowerPlate : hit.upperPlate;
    collision.target         = lowerIsSource ? hit.upperPlate : hit.lowerPlate;
    collision.anchorCell     = lowerIsSource ? lowerAnchor.value() : hit.upperCell;
    collision.startMy        = state.timeMy;
    collision.lastHitMy      = state.timeMy;
    if (std::min(upperSize, lowerSize) <= SMALL_TERRANE_CELLS) {
        weld(state, collision);
        return;
    }
    state.collisions.push_back(collision);
}

void registerHit(TectonicState& state, const StepEvents::Hit& hit) {
    const Plate& upper = state.plates[static_cast<std::size_t>(hit.upperPlate)];
    if (!isContinentalAt(state, upper, hit.upperCell)) {
        return;
    }
    spillExcess(state, hit.upperPlate, hit.upperCell);
    Collision* const collision = findCollision(state, hit.upperPlate, hit.lowerPlate);
    if (collision == nullptr) {
        openCollision(state, hit);
        return;
    }
    collision->lastHitMy = state.timeMy;
    if (collision->source == hit.upperPlate) {
        collision->anchorCell = hit.upperCell;
        return;
    }
    const std::optional<uint32_t> anchor =
        continentalNeighbor(state, hit.lowerPlate, hit.lowerCell);
    if (anchor.has_value()) {
        collision->anchorCell = anchor.value();
    }
}

/// Draws the two plates' angular velocities together, sharing the change by inverse mass.
void dampRelativeMotion(TectonicState& state, const Collision& collision, float stepMy) {
    Plate& source          = state.plates[static_cast<std::size_t>(collision.source)];
    Plate& target          = state.plates[static_cast<std::size_t>(collision.target)];
    const float sourceMass = plateMass(source);
    const float targetMass = plateMass(target);
    const float share      = std::min(1.0f, stepMy / DAMPING_MY);
    const Vec3 relative    = subtract(source.omega, target.omega);
    source.omega =
        subtract(source.omega, scale(relative, share * targetMass / (sourceMass + targetMass)));
    target.omega =
        add(target.omega, scale(relative, share * sourceMass / (sourceMass + targetMass)));
}

} // namespace

float plateMass(const Plate& plate) {
    return static_cast<float>(plate.cells) +
           CONTINENT_EXTRA_MASS * static_cast<float>(plate.continentalCells);
}

std::vector<uint32_t> continentOf(TectonicState& state, int32_t plate, uint32_t start,
                                  uint32_t mark) {
    const Plate& owner = state.plates[static_cast<std::size_t>(plate)];
    std::vector<uint32_t> cells;
    if (!isContinentalAt(state, owner, start)) {
        return cells;
    }
    state.stamp[start] = mark;
    cells.push_back(start);
    for (std::size_t next = 0; next < cells.size(); ++next) {
        for (const uint32_t neighbor : state.grid.neighbors(cells[next])) {
            if (state.stamp[neighbor] != mark && isContinentalAt(state, owner, neighbor)) {
                state.stamp[neighbor] = mark;
                cells.push_back(neighbor);
            }
        }
    }
    return cells;
}

void resolveCollisions(TectonicState& state, const StepEvents& events, float stepMy) {
    for (const StepEvents::Hit& hit : events.hits) {
        registerHit(state, hit);
    }
    for (std::size_t index = state.collisions.size(); index-- > 0;) {
        const Collision collision = state.collisions[index];
        const bool gone = !state.plates[static_cast<std::size_t>(collision.source)].alive ||
                          !state.plates[static_cast<std::size_t>(collision.target)].alive ||
                          state.timeMy - collision.lastHitMy > FORGET_MY;
        const bool due  = state.timeMy - collision.startMy >= DOCK_DELAY_MY;
        if (!gone && !due) {
            dampRelativeMotion(state, collision, stepMy);
            continue;
        }
        if (!gone) {
            weld(state, collision);
        }
        state.collisions.erase(state.collisions.begin() + static_cast<std::ptrdiff_t>(index));
    }
}

} // namespace aoc::map::gen::tectonics
