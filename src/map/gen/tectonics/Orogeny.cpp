/**
 * @file Orogeny.cpp
 * @brief Arc growth: every subducted cell feeds crust to the overriding plate behind its trench.
 */

#include "aoc/map/gen/tectonics/Orogeny.hpp"

#include <algorithm>

namespace aoc::map::gen::tectonics {

namespace {

constexpr uint64_t ARC_TAG     = 0x41524353ULL; // "ARCS"
constexpr uint64_t VOLCANO_TAG = 0x564F4C43ULL; // "VOLC"

constexpr float ARC_REACH_KM        = 600.0f;
constexpr float ARC_RISE_START_KM   = 60.0f;
constexpr float ARC_PEAK_START_KM   = 170.0f;
constexpr float ARC_PEAK_END_KM     = 340.0f;
constexpr float FOREARC_SHARE       = 0.15f;
constexpr float VOLCANIC_SHARE      = 1.0f;  // only the arc's crest, where growth peaks, erupts
constexpr float MAGMATIC_SHARE      = 0.25f; // growth an arc keeps when its plate is not advancing
constexpr float FULL_SQUEEZE        = 0.5f;  // advance share at which a margin is fully compressed
constexpr float ANDEAN_GAIN_KM      = 0.45f; // peak thickening per subducted cell
constexpr float ISLAND_GAIN_KM      = 0.35f;
constexpr float MAX_TRENCH_FLUX     = 3.0f; // subducted cells one trench cell may count per step
constexpr float ANDEAN_CEILING_KM   = 68.0f;
constexpr float ISLAND_CEILING_KM   = 34.0f;
constexpr float CEILING_ROOM_KM     = 12.0f; // growth fades over this span below the ceiling
constexpr float ARC_NOISE_FREQUENCY = 14.0f;
constexpr float ARC_NOISE_FLOOR     = 0.5f;

constexpr float ISLAND_NEAR_KM       = 110.0f;
constexpr float ISLAND_FAR_KM        = 340.0f;
constexpr float ARC_MATURE_KM        = 16.0f; // a sea-floor pile this thick has become arc crust
constexpr float VOLCANO_FREQUENCY    = 40.0f;
constexpr float VOLCANO_GATE         = 0.55f;  // volcano noise below this builds no cone
constexpr float VOLCANO_M_PER_KM     = 900.0f; // cone height per km of arc growth
constexpr float VOLCANO_MAX_HEIGHT_M = 2600.0f;

/// One lattice cell reached while walking inland, and the trench cell that feeds it.
struct ArcCell {
    uint32_t cell   = 0;
    uint32_t source = 0;
};

/// This step's trench cells of one plate, what sank under each and how hard it was squeezed.
struct Trench {
    std::vector<uint32_t> cells;
    std::vector<float> flux;    ///< Cells that sank under the trench cell.
    std::vector<float> squeeze; ///< Compression of the margin, 0 to 1.
};

Trench gatherTrench(const Plate& plate, std::vector<StepEvents::Front> fronts) {
    std::sort(
        fronts.begin(), fronts.end(),
        [](const StepEvents::Front& a, const StepEvents::Front& b) { return a.cell < b.cell; });
    Trench trench;
    for (const StepEvents::Front& front : fronts) {
        if (plate.crustAt[front.cell] == NO_CRUST) {
            continue;
        }
        const float squeeze = std::min(1.0f, front.compression / FULL_SQUEEZE);
        if (!trench.cells.empty() && trench.cells.back() == front.cell) {
            trench.flux.back()    = std::min(MAX_TRENCH_FLUX, trench.flux.back() + 1.0f);
            trench.squeeze.back() = std::max(trench.squeeze.back(), squeeze);
            continue;
        }
        trench.cells.push_back(front.cell);
        trench.flux.push_back(1.0f);
        trench.squeeze.push_back(squeeze);
    }
    return trench;
}

/// Share of the peak thickening at `distanceKm` behind the trench.
float arcProfile(float distanceKm) {
    if (distanceKm < ARC_RISE_START_KM) {
        return FOREARC_SHARE;
    }
    if (distanceKm < ARC_PEAK_START_KM) {
        const float rise =
            (distanceKm - ARC_RISE_START_KM) / (ARC_PEAK_START_KM - ARC_RISE_START_KM);
        return lerp(FOREARC_SHARE, 1.0f, rise);
    }
    if (distanceKm <= ARC_PEAK_END_KM) {
        return 1.0f;
    }
    const float fade = 1.0f - (distanceKm - ARC_PEAK_END_KM) / (ARC_REACH_KM - ARC_PEAK_END_KM);
    return fade > 0.0f ? fade * fade : 0.0f;
}

/// Raises a volcanic cone on young arc crust where the volcano noise allows one.
void buildVolcano(const TectonicState& state, Crust& piece, float addedKm) {
    const float noise = spreadNoise(state.grid.center(piece.cell), VOLCANO_FREQUENCY, 2,
                                    state.config.seed ^ VOLCANO_TAG);
    if (noise >= VOLCANO_GATE) {
        piece.edificeM =
            std::min(VOLCANO_MAX_HEIGHT_M, piece.edificeM + addedKm * VOLCANO_M_PER_KM);
    }
}

void thickenContinental(const TectonicState& state, Crust& piece, float profile, float supply,
                        float squeeze) {
    const bool island   = piece.orogeny == OrogenyKind::IslandArc;
    const float ceiling = island ? ISLAND_CEILING_KM : ANDEAN_CEILING_KM;
    const float room    = std::clamp((ceiling - piece.thicknessKm) / CEILING_ROOM_KM, 0.0f, 1.0f);
    const float gainKm =
        island ? ISLAND_GAIN_KM : ANDEAN_GAIN_KM * lerp(MAGMATIC_SHARE, 1.0f, squeeze);
    const float addedKm = gainKm * profile * supply * room;
    piece.thicknessKm += addedKm;
    if (profile < VOLCANIC_SHARE || addedKm <= 0.0f) {
        return;
    }
    piece.arcMy = state.timeMy;
    piece.arcSpanMy += state.config.stepMy;
    piece.orogenyMy = state.timeMy;
    if (!island) {
        piece.orogeny = OrogenyKind::Andean;
        return;
    }
    buildVolcano(state, piece, addedKm);
}

/// Piles arc rock on sea floor inside the arc band; a thick enough pile turns into arc crust.
void thickenSeaFloor(const TectonicState& state, Crust& piece, float distanceKm, float supply) {
    if (distanceKm < ISLAND_NEAR_KM || distanceKm > ISLAND_FAR_KM) {
        return;
    }
    piece.thicknessKm += ISLAND_GAIN_KM * supply;
    piece.arcMy = state.timeMy;
    piece.arcSpanMy += state.config.stepMy;
    if (piece.thicknessKm < ARC_MATURE_KM) {
        return;
    }
    piece.type      = CrustType::Continental;
    piece.birthMy   = state.timeMy;
    piece.orogenyMy = state.timeMy;
    piece.orogeny   = OrogenyKind::IslandArc;
}

/// Grows one cell by the share of its trench cell's flux that reaches it.
void growAt(TectonicState& state, uint32_t id, float distanceKm, float flux, float squeeze) {
    Crust& piece       = state.crust[id];
    const float noise  = spreadNoise(state.grid.center(piece.cell), ARC_NOISE_FREQUENCY, 2,
                                     state.config.seed ^ ARC_TAG);
    const float supply = flux * (ARC_NOISE_FLOOR + noise);
    if (piece.type == CrustType::Oceanic) {
        thickenSeaFloor(state, piece, distanceKm, supply);
        return;
    }
    thickenContinental(state, piece, arcProfile(distanceKm), supply, squeeze);
}

/// Walks inland from this step's trench cells of one plate, growing crust ring by ring.
void growBehindTrench(TectonicState& state, std::size_t plateIndex, const Trench& trench) {
    const Plate& plate  = state.plates[plateIndex];
    const uint32_t mark = nextStamp(state);
    std::vector<ArcCell> ring;
    for (std::size_t source = 0; source < trench.cells.size(); ++source) {
        state.stamp[trench.cells[source]] = mark;
        ring.push_back(ArcCell{trench.cells[source], static_cast<uint32_t>(source)});
    }
    std::vector<ArcCell> next;
    std::vector<float> sharers(trench.cells.size());
    for (float distanceKm = 0.0f; distanceKm <= ARC_REACH_KM && !ring.empty();
         distanceKm += state.cellKm) {
        std::fill(sharers.begin(), sharers.end(), 0.0f);
        for (const ArcCell& reached : ring) {
            sharers[reached.source] += 1.0f;
        }
        next.clear();
        for (const ArcCell& reached : ring) {
            growAt(state, plate.crustAt[reached.cell], distanceKm,
                   trench.flux[reached.source] / sharers[reached.source],
                   trench.squeeze[reached.source]);
            for (const uint32_t neighbor : state.grid.neighbors(reached.cell)) {
                if (state.stamp[neighbor] != mark && plate.crustAt[neighbor] != NO_CRUST) {
                    state.stamp[neighbor] = mark;
                    next.push_back(ArcCell{neighbor, reached.source});
                }
            }
        }
        ring.swap(next);
    }
}

} // namespace

void growArcs(TectonicState& state, const StepEvents& events) {
    for (std::size_t plateIndex = 0; plateIndex < state.plates.size(); ++plateIndex) {
        if (events.fronts[plateIndex].empty()) {
            continue;
        }
        const Trench trench = gatherTrench(state.plates[plateIndex], events.fronts[plateIndex]);
        growBehindTrench(state, plateIndex, trench);
    }
}

} // namespace aoc::map::gen::tectonics
