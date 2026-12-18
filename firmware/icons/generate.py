"""Writes the home screen's output status icons as LVGL 4-bit alpha images.

The fan (WIND) and heater (FIRE) icons are FontAwesome glyphs from LVGL's own
scripts/built_in_font, rendered by lv_font_conv. The vent icons are drawn here: a tiny outline of
the dryer whose rear (right) or bottom wall has a gap with an airflow arrow while the vent is open,
out of the rear and in through the bottom, and a solid wall while it is closed. The UI recolours
the alpha masks.

Needs lv_font_conv. Run from firmware/icons: python3 generate.py > status_icons.hpp
"""
import math
import os
import re
import subprocess
import tempfile

LVGL_DIR = os.environ.get("LVGL_DIR", "../../lvgl")
FONT_AWESOME = os.path.join(LVGL_DIR, "scripts/built_in_font/FontAwesome5-Solid+Brands+Regular.woff")
GLYPHS = {"fan": 0xF72E, "heater": 0xF06D}  # WIND, FIRE.
GLYPH_SIZE = 18
VENT_SIZE = 18  # The outlines are drawn on a 14 x 14 grid and scaled to this.
GRID = 14
SUPERSAMPLE = 4


def glyphs():
    """Renders the glyphs with lv_font_conv and returns {name: (width, height, rows of 0-15)}."""
    with tempfile.TemporaryDirectory() as folder:
        output = os.path.join(folder, "glyphs.c")
        codes = ",".join(str(code) for code in sorted(GLYPHS.values()))
        subprocess.run(["lv_font_conv", "--bpp", "4", "--size", str(GLYPH_SIZE), "--no-compress",
                        "--font", FONT_AWESOME, "-r", codes, "--format", "lvgl", "-o", output], check=True)
        source = open(output).read()
    bitmap_text = source.split("glyph_bitmap[] = {", 1)[1].split("};", 1)[0]
    bitmap = [int(value, 16) for value in re.findall(r"0x[0-9a-fA-F]+", re.sub(r"/\*.*?\*/", "", bitmap_text))]
    boxes = re.findall(r"\.bitmap_index = (\d+), \.adv_w = \d+, \.box_w = (\d+), \.box_h = (\d+)", source)[1:]
    result = {}
    for (name, _), (index, width, height) in zip(sorted(GLYPHS.items(), key=lambda item: item[1]), boxes):
        index, width, height = int(index), int(width), int(height)
        nibbles = []
        for byte in bitmap[index:index + (width * height + 1) // 2]:
            nibbles += [byte >> 4, byte & 0xF]
        result[name] = (width, height, [nibbles[y * width:(y + 1) * width] for y in range(height)])
    return result


def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy or 1)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def in_poly(px, py, pts):
    inside = False
    for i in range(len(pts)):
        (x1, y1), (x2, y2) = pts[i], pts[(i + 1) % len(pts)]
        if (y1 > py) != (y2 > py) and px < x1 + (py - y1) * (x2 - x1) / (y2 - y1):
            inside = not inside
    return inside


def line(ax, ay, bx, by, width):
    return lambda x, y: seg_dist(x, y, ax, ay, bx, by) <= width / 2


def poly(*pts):
    return lambda x, y: in_poly(x, y, pts)


def union(*shapes):
    return lambda x, y: any(shape(x, y) for shape in shapes)


def minus(a, b):
    return lambda x, y: a(x, y) and not b(x, y)


def arc(cx, cy, r, start, end, width):
    """A band along a circle from start to end degrees, clockwise on screen (y grows down)."""
    def inside(x, y):
        if abs(math.hypot(x - cx, y - cy) - r) > width / 2:
            return False
        angle = math.degrees(math.atan2(y - cy, x - cx)) % 360
        return (angle - start) % 360 <= (end - start) % 360
    return inside


def arrowhead(cx, cy, r, angle, length, half_width):
    """A triangle at the clockwise end of an arc, pointing along it."""
    a = math.radians(angle)
    px, py = cx + r * math.cos(a), cy + r * math.sin(a)
    tx, ty = -math.sin(a), math.cos(a)
    nx, ny = math.cos(a), math.sin(a)
    return poly((px + nx * half_width, py + ny * half_width), (px + tx * length, py + ty * length),
                (px - nx * half_width, py - ny * half_width))


# Drawn on a 14 x 14 grid.
ring = minus(poly((0, 0), (14, 0), (14, 14), (0, 14)), poly((1.6, 1.6), (12.4, 1.6), (12.4, 12.4), (1.6, 12.4)))
rear_gap = poly((11, 4.5), (14, 4.5), (14, 9.5), (11, 9.5))
bottom_gap = poly((4.5, 11), (9.5, 11), (9.5, 14), (4.5, 14))

# An isometric box: the hexagon outline and the three edges that meet at the near corner.
_top, _right_up, _right_down, _bottom = (7, 0.9), (13, 4.1), (13, 10.1), (7, 13.3)
_left_down, _left_up, _near = (1, 10.1), (1, 4.1), (7, 7.3)
_outline = [_top, _right_up, _right_down, _bottom, _left_down, _left_up]
cube = union(*(line(*a, *b, 1.5) for a, b in zip(_outline, _outline[1:] + _outline[:1])),
             line(*_left_up, *_near, 1.5), line(*_right_up, *_near, 1.5), line(*_near, *_bottom, 1.5))

# Chamber trend arrows, drawn next to its temperature.
arrow_up = union(line(7, 13, 7, 5.5, 2.2), poly((2.6, 7.2), (7, 1.4), (11.4, 7.2)))
arrow_down = union(line(7, 1, 7, 8.5, 2.2), poly((2.6, 6.8), (7, 12.6), (11.4, 6.8)))

# Spool rotation: two arrows chasing round a circle. Interval adds clock hands in the middle;
# off is struck through.
_spin = union(arc(7, 7, 5, 200, 300, 1.8), arrowhead(7, 7, 5, 298, 4.2, 3.0),
              arc(7, 7, 5, 20, 120, 1.8), arrowhead(7, 7, 5, 118, 4.2, 3.0))
_hands = union(line(7, 7.4, 7, 4.6, 1.5), line(7, 7.4, 9.2, 7.4, 1.5))
_slash = line(1.6, 1.6, 12.4, 12.4, 1.5)
rotation_continuous = _spin
rotation_interval = union(_spin, _hands)
# The arrows struck through, with a narrow clear margin along the stroke.
rotation_off = union(minus(_spin, line(1.6, 1.6, 12.4, 12.4, 3.0)), _slash)

# The lid: a box with its lid shut, or raised on its left hinge.
_body = union(line(1, 6.5, 1, 13.2, 1.5), line(13, 6.5, 13, 13.2, 1.5), line(1, 13.2, 13, 13.2, 1.5))
lid_closed = union(_body, line(0.6, 4.4, 13.4, 4.4, 2.0))
lid_open = union(_body, line(1.2, 4.8, 8.6, 0.9, 2.0))

SHAPES = {
    "rotationContinuous": rotation_continuous,
    "rotationInterval": rotation_interval,
    "rotationOff": rotation_off,
    "lidClosed": lid_closed,
    "lidOpen": lid_open,
    "trendUp": arrow_up,
    "trendDown": arrow_down,
    "chamber": cube,  # A 3D box for the chamber, beside its air temperature.
    "ventRearClosed": union(ring, poly((11, 4.5), (14, 4.5), (14, 9.5), (11, 9.5))),
    "ventRearOpen": union(minus(ring, rear_gap), line(4, 7, 10.5, 7, 2.0), poly((9, 3.6), (13.8, 7), (9, 10.4))),
    "ventBottomClosed": union(ring, poly((4.5, 11), (9.5, 11), (9.5, 14), (4.5, 14))),
    "ventBottomOpen": union(minus(ring, bottom_gap), line(7, 14, 7, 6, 2.0), poly((3.6, 7.5), (7, 3), (10.4, 7.5))),
}


def draw(shape):
    rows = []
    for y in range(VENT_SIZE):
        row = []
        for x in range(VENT_SIZE):
            scale = GRID / VENT_SIZE
            hits = sum(shape((x + (i + 0.5) / SUPERSAMPLE) * scale, (y + (j + 0.5) / SUPERSAMPLE) * scale)
                       for i in range(SUPERSAMPLE) for j in range(SUPERSAMPLE))
            row.append(round(15 * hits / SUPERSAMPLE ** 2))
        rows.append(row)
    return VENT_SIZE, VENT_SIZE, rows


def pack(rows):
    """LV_IMG_CF_ALPHA_4BIT: two pixels a byte, the even pixel in the high nibble, rows byte-aligned."""
    data = []
    for row in rows:
        padded = row + [0] * (len(row) % 2)
        data += [(padded[i] << 4) | padded[i + 1] for i in range(0, len(padded), 2)]
    return data


icons = {name: image for name, image in glyphs().items()}
icons.update({name: draw(shape) for name, shape in SHAPES.items()})

print("// Generated by icons/generate.py; change the shapes or glyphs there, not these bytes.")
print("#pragma once")
print()
print("#include <cstdint>")
print()
print("namespace h1::icons {")
print()
print("struct Icon {")
print("    std::uint16_t width;")
print("    std::uint16_t height;")
print("    const std::uint8_t* data;")
print("    std::uint32_t size;")
print("};")
for name, (width, height, rows) in icons.items():
    data = pack(rows)
    print()
    for row in rows:
        print("// " + "".join(" .:-=+*#%@"[min(9, v * 10 // 16)] for v in row))
    print(f"inline constexpr std::uint8_t {name}Data[]{{")
    for i in range(0, len(data), 14):
        print("    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 14]) + ",")
    print("};")
    print(f"inline constexpr Icon {name}{{{width}, {height}, {name}Data, sizeof {name}Data}};")
print()
print("}  // namespace h1::icons")
