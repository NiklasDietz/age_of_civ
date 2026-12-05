#!/usr/bin/env python3
"""Render an aoc_mapgen CSV dump as a PNG so map SHAPE can be judged by eye.

Why this exists. The continent-realism programme is measured with
tools/mapgen_metrics.py, and numbers found four real defects -- but the two
things numbers did NOT catch (a single blob landmass, dead-straight coasts
running most of the map height) were both obvious the moment anyone looked at
the map. Elevation percentiles cannot tell you that a coastline is a straight
line; a picture can.

Panels:
  terrain  -- game terrain colours, the map as a player sees it
  plates   -- plate id as a hue, land shaded darker than ocean, plate
              boundaries drawn black. This is the panel that answers "is the
              coastline following a plate boundary?", which per-plate aggregate
              stats (--dump-plates gives bbox + centroid only) cannot.
  hillshade -- the 720x360 equirectangular elevation raster lit from the
              north-west. It is NOT a hex panel (the raster is equirectangular,
              the hex panels are Lambert equal-area), so it sits below them and
              is never overlaid. Drawn only when MAP_elevation.f32 exists next to
              a CSV that carries the ElevationTier column.

The terrain panel also draws river edges from RiverEdgeMask, one line on the
boundary between the two tiles that share the edge.

Usage:
    python3 tools/mapgen_render.py MAP.csv [-o OUT.png] [--scale N]
    python3 tools/mapgen_render.py MAP.csv --panel plates

The CSV is the `aoc_mapgen --format csv` dump and must carry the PlateId
and RiverEdgeMask columns. Odd rows are shifted half a tile to honour the hex
offset layout, so diagonal features do not read as staircases that are not
there.
"""

from __future__ import annotations

import argparse
import csv
import math
import struct
import sys
from pathlib import Path

try:
    from PIL import Image, ImageDraw
except ImportError:
    sys.exit("error: Pillow required -- pip install --user Pillow")

# Transcribed from aoc::map::terrainColor (include/aoc/map/Terrain.hpp) so a
# rendered map and an in-game screenshot are directly comparable. Coast and
# ShallowWater share one colour in the game; they are split by one shade here
# because telling the shelf from the adjacent-to-land ring is exactly what this
# diagnostic is for.
TERRAIN_RGB = {
    "Ocean":         (0x16, 0x32, 0x4A),  # abyssal
    "Coast":         (0x3E, 0x7A, 0x9E),  # shelf
    "Shallow Water": (0x35, 0x6B, 0x8C),  # shelf, one shade deeper
    "Desert":        (0xC7, 0xB1, 0x83),  # sand
    "Plains":        (0x9A, 0xA4, 0x5F),  # olive
    "Grassland":     (0x6D, 0x9A, 0x4E),  # meadow
    "Tundra":        (0x8E, 0x96, 0x89),  # lichen
    "Snow":          (0xDD, 0xE3, 0xE6),  # snow
    "Mountain":      (0x6B, 0x64, 0x59),  # rock
}
UNKNOWN_RGB = (0xFF, 0x00, 0xFF)

# 20 well-separated hues for plate ids; ids repeat past 20, which is fine
# because adjacency is what matters and plate counts run 10-13.
PLATE_RGB = [
    (0xE6, 0x19, 0x4B), (0x3C, 0xB4, 0x4B), (0xFF, 0xE1, 0x19), (0x43, 0x63, 0xD8),
    (0xF5, 0x82, 0x31), (0x91, 0x1E, 0xB4), (0x46, 0xF0, 0xF0), (0xF0, 0x32, 0xE6),
    (0xBF, 0xEF, 0x45), (0xFA, 0xBE, 0xD4), (0x46, 0x99, 0x90), (0xDC, 0xBE, 0xFF),
    (0x9A, 0x63, 0x24), (0xFF, 0xFA, 0xC8), (0x80, 0x00, 0x00), (0xAA, 0xFF, 0xC3),
    (0x80, 0x80, 0x00), (0xFF, 0xD8, 0xB1), (0x00, 0x00, 0x75), (0xA9, 0xA9, 0xA9),
]
WATER_NAMES = {"Ocean", "Coast", "Shallow Water"}
RIVER_RGB = (0x2C, 0x7B, 0xFF)

# aoc::hex::DIRECTIONS (include/aoc/map/HexCoord.hpp); bit d of RiverEdgeMask is
# the edge shared with the neighbour in direction d, as in MapRenderer::drawRiverEdges.
HEX_DIRECTIONS = ((1, 0), (1, -1), (0, -1), (-1, 0), (-1, 1), (0, 1))
RIVER_MASK_BITS = 6

# Raster geometry, from GLOBE_RASTER_COLUMNS/ROWS (include/aoc/map/gen/PlanetLayers.hpp).
RASTER_LON_CELLS = 720
RASTER_LAT_CELLS = 360
RASTER_CELL_DEG = 0.5
RASTER_BYTES = RASTER_LON_CELLS * RASTER_LAT_CELLS * 4
RASTER_SUFFIX = "_elevation.f32"
EARTH_RADIUS_M = 6_371_000.0

# Hillshade lighting and look. The relief is gentle against a 55 km cell, so the
# vertical axis is exaggerated or every slope reads as flat.
SUN_AZIMUTH_DEG = 315.0
SUN_ALTITUDE_DEG = 45.0
VERTICAL_EXAGGERATION = 40.0
MIN_COS_LAT = 0.02
LAND_BASE_RGB = (0xA8, 0xA2, 0x7C)
WATER_BASE_RGB = (0x2A, 0x5A, 0x7E)
SHADE_GAIN = 1.4
PANEL_GAP = 4


def load(path):
    rows = {}
    width = height = 0
    with open(path, newline="") as fh:
        reader = csv.DictReader(fh)
        has_tier = "ElevationTier" in (reader.fieldnames or ())
        for r in reader:
            c, y = int(r["Col"]), int(r["Row"])
            rows[(c, y)] = r
            width = max(width, c + 1)
            height = max(height, y + 1)
    if not rows:
        sys.exit(f"error: {path} has no rows")
    return rows, width, height, has_tier


def hex_neighbours(col, row, width, height):
    """Offset ("odd-r"-style) hex neighbours with longitude wrap, matching
    aoc::hex::neighbors so a boundary drawn here is the boundary the game sees."""
    shift = 1 if (row & 1) else -1
    for dc, dr in ((-1, 0), (1, 0), (0, -1), (0, 1), (shift, -1), (shift, 1)):
        nc, nr = (col + dc) % width, row + dr
        if 0 <= nr < height:
            yield nc, nr


def render(rows, width, height, panel, scale):
    # Odd rows are offset half a tile, so work at 2x internally and shift by
    # one half-tile; otherwise the hex stagger reads as jagged vertical edges
    # and every diagonal coast looks like a staircase artifact that is not real.
    sub = max(2, scale)
    img = Image.new("RGB", (width * sub, height * sub), (0, 0, 0))
    px = img.load()

    for (col, row), r in rows.items():
        terrain = r["Terrain"]
        is_water = terrain in WATER_NAMES
        if panel == "terrain":
            rgb = TERRAIN_RGB.get(terrain, UNKNOWN_RGB)
        else:
            pid = int(r.get("PlateId", 255))
            if pid == 255:
                rgb = (0x20, 0x20, 0x20)
            else:
                base = PLATE_RGB[pid % len(PLATE_RGB)]
                # Ocean washed toward blue-dark, land at full saturation: the
                # eye needs to separate "which plate" from "land or sea" at a
                # glance, and hue alone cannot carry both.
                rgb = tuple(v // 3 for v in base) if is_water else base
        x0 = col * sub + (sub // 2 if (row & 1) else 0)
        for dy in range(sub):
            for dx in range(sub):
                px[(x0 + dx) % (width * sub), row * sub + dy] = rgb

    if panel == "plates":
        # Outline boundary tiles by writing pixels directly rather than with
        # ImageDraw rectangles: a tile straddling the antimeridian wraps to
        # x1 < x0, which the rectangle primitive rejects.
        for (col, row), r in rows.items():
            pid = int(r.get("PlateId", 255))
            if all(int(rows[(nc, nr)].get("PlateId", 255)) == pid
                   for nc, nr in hex_neighbours(col, row, width, height)):
                continue
            x0 = col * sub + (sub // 2 if (row & 1) else 0)
            for dy in range(sub):
                for dx in range(sub):
                    if dx in (0, sub - 1) or dy in (0, sub - 1):
                        px[(x0 + dx) % (width * sub), row * sub + dy] = (0, 0, 0)
    if panel == "terrain":
        draw_rivers(img, rows, width, height, sub)
    return img


def tile_centre(col, row, sub):
    """Pixel centre of a tile in the half-tile-staggered hex panel."""
    return col * sub + (sub // 2 if (row & 1) else 0) + sub / 2, row * sub + sub / 2


def neighbour_offset(col, row, direction):
    """Offset coordinates of the neighbour in `direction`, via odd-r axial maths so
    the order is aoc::hex::neighbors; the column is not wrapped."""
    dq, dr = HEX_DIRECTIONS[direction]
    q = col - (row - (row & 1)) // 2 + dq
    r = row + dr
    return q + (r - (r & 1)) // 2, r


def draw_rivers(img, rows, width, height, sub):
    """Draw each RiverEdgeMask edge as a line across the boundary between the
    two tiles sharing it, at the midpoint of their centres."""
    draw = ImageDraw.Draw(img)
    line_width = max(1, sub // 3)
    for (col, row), r in rows.items():
        mask = int(r.get("RiverEdgeMask", 0))
        for direction in range(RIVER_MASK_BITS):
            if not mask & (1 << direction):
                continue
            ncol, nrow = neighbour_offset(col, row, direction)
            if not 0 <= nrow < height:
                continue
            ax, ay = tile_centre(col, row, sub)
            bx, by = tile_centre(ncol, nrow, sub)
            mx, my = (ax + bx) / 2, (ay + by) / 2
            length = math.hypot(bx - ax, by - ay)
            px, py = -(by - ay) / length * sub / 2, (bx - ax) / length * sub / 2
            for wrap in (-width * sub, 0, width * sub):
                draw.line([(mx - px + wrap, my - py), (mx + px + wrap, my + py)],
                          fill=RIVER_RGB, width=line_width)


def load_raster(path):
    """Read the little-endian float32 raster, row 0 = south."""
    data = Path(path).read_bytes()
    if len(data) != RASTER_BYTES:
        sys.exit(f"error: load_raster: {path} is {len(data)} bytes, expected {RASTER_BYTES}")
    return struct.unpack(f"<{RASTER_LON_CELLS * RASTER_LAT_CELLS}f", data)


def hillshade(raster):
    """Equirectangular hillshade, north up. Gradients use metres per cell, with
    the east-west spacing shrinking by cos(latitude)."""
    lon_n, lat_n = RASTER_LON_CELLS, RASTER_LAT_CELLS
    cell_m = math.radians(RASTER_CELL_DEG) * EARTH_RADIUS_M
    zenith = math.radians(90.0 - SUN_ALTITUDE_DEG)
    azimuth = math.radians(SUN_AZIMUTH_DEG)
    img = Image.new("RGB", (lon_n, lat_n))
    px = img.load()
    for lat in range(lat_n):
        lat_deg = -90.0 + (lat + 0.5) * RASTER_CELL_DEG
        dx_m = cell_m * max(math.cos(math.radians(lat_deg)), MIN_COS_LAT)
        south_start = max(lat - 1, 0) * lon_n
        north_start = min(lat + 1, lat_n - 1) * lon_n
        south = raster[south_start:south_start + lon_n]
        north = raster[north_start:north_start + lon_n]
        here = raster[lat * lon_n:(lat + 1) * lon_n]
        for lon in range(lon_n):
            dzdx = (here[(lon + 1) % lon_n] - here[lon - 1]) / (2 * dx_m)
            dzdy = (north[lon] - south[lon]) / (2 * cell_m)
            dzdx, dzdy = dzdx * VERTICAL_EXAGGERATION, dzdy * VERTICAL_EXAGGERATION
            slope = math.atan(math.hypot(dzdx, dzdy))
            # Compass bearings (clockwise from north); dzdy grows northward, so the
            # downslope direction in (east, north) is (-dzdx, -dzdy).
            aspect = math.atan2(-dzdx, -dzdy)
            light = (math.cos(zenith) * math.cos(slope) +
                     math.sin(zenith) * math.sin(slope) * math.cos(azimuth - aspect))
            base = LAND_BASE_RGB if here[lon] >= 0.0 else WATER_BASE_RGB
            shade = max(0.0, light)
            px[(lon, lat_n - 1 - lat)] = tuple(min(255, int(v * shade * SHADE_GAIN)) for v in base)
    return img


def stack_panels(panels):
    """Stack panels top to bottom, left-aligned, PANEL_GAP black pixels apart."""
    out = Image.new("RGB", (max(p.width for p in panels),
                            sum(p.height for p in panels) + PANEL_GAP * (len(panels) - 1)))
    y = 0
    for p in panels:
        out.paste(p, (0, y))
        y += p.height + PANEL_GAP
    return out


def raster_path_for(csv_path):
    p = Path(csv_path)
    return p.with_name(p.stem + RASTER_SUFFIX)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv_path")
    ap.add_argument("-o", "--out", default=None)
    ap.add_argument("--panel", choices=("terrain", "plates", "hillshade", "all"), default="all",
                    help="all = terrain, plates and (when the raster exists) hillshade")
    ap.add_argument("--scale", type=int, default=4, help="pixels per tile (min 2)")
    args = ap.parse_args()

    rows, width, height, has_tier = load(args.csv_path)
    out = Path(args.out) if args.out else Path(args.csv_path).with_suffix(".png")
    raster_path = raster_path_for(args.csv_path)
    has_raster = has_tier and raster_path.is_file()

    wanted = ("terrain", "plates", "hillshade") if args.panel == "all" else (args.panel,)
    if "hillshade" in wanted and not has_raster:
        if args.panel == "hillshade":
            sys.exit(f"error: main: no hillshade without {raster_path} and an ElevationTier column")
        wanted = tuple(w for w in wanted if w != "hillshade")
        print(f"no hillshade panel: {raster_path} or the ElevationTier column is missing")
    panels = [hillshade(load_raster(raster_path)) if w == "hillshade"
              else render(rows, width, height, w, args.scale) for w in wanted]
    img = stack_panels(panels)

    img.save(out)
    print(f"wrote {out} ({img.width}x{img.height})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
