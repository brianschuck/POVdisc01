import argparse
import math
import os
import re
import numpy as np
from PIL import Image


def sanitize_identifier(name: str) -> str:
    ident = re.sub(r"[^0-9a-zA-Z_]", "_", name)
    if ident and ident[0].isdigit():
        ident = "_" + ident
    return ident.upper() or "POLAR_IMAGE"


def convert_image_to_polar(
    input_path: str,
    output_header: str,
    array_name: str = None,
    angle_steps: int = 360,
    num_rings: int = 32,
    hub_ratio: float = 0.15,
    rotation_offset_deg: float = 0.0,
    gamma: float = 2.2,
    preview_path: str = None,
):
    img = Image.open(input_path).convert("RGBA")

    # Composite transparent PNGs onto a pure black background (black = LEDs off)
    black_bg = Image.new("RGBA", img.size, (0, 0, 0, 255))
    img = Image.alpha_composite(black_bg, img).convert("RGB")

    # Center-crop to a square so circles stay round
    w, h = img.size
    side = min(w, h)
    left = (w - side) // 2
    top = (h - side) // 2
    img = img.crop((left, top, left + side, top + side))

    pixels = np.asarray(img, dtype=np.float32) / 255.0
    cx = (side - 1) / 2.0
    cy = (side - 1) / 2.0
    max_radius = side / 2.0

    # Polar grid: [angle_steps][num_rings][3]
    polar_rgb = np.zeros((angle_steps, num_rings, 3), dtype=np.uint8)

    for deg in range(angle_steps):
        # 0° = 12 o'clock (top: x=0, y=-1), increasing clockwise
        theta = math.radians(deg + rotation_offset_deg)
        sin_t = math.sin(theta)
        cos_t = math.cos(theta)

        for ring in range(num_rings):
            # Map ring 0..(num_rings-1) from hub_ratio..1.0 of image radius
            norm_r = hub_ratio + (1.0 - hub_ratio) * (ring / float(num_rings - 1))
            r_px = norm_r * (max_radius - 1.0)

            px = int(round(cx + r_px * sin_t))
            py = int(round(cy - r_px * cos_t))
            px = max(0, min(side - 1, px))
            py = max(0, min(side - 1, py))

            rgb = pixels[py, px]
            # Apply gamma correction so colors pop on DotStar LEDs
            corrected = np.power(np.clip(rgb, 0.0, 1.0), gamma) * 255.0
            polar_rgb[deg, ring] = np.round(corrected).astype(np.uint8)

    if not array_name:
        base = os.path.splitext(os.path.basename(input_path))[0]
        array_name = sanitize_identifier(base)

    # Write C++ header file
    os.makedirs(os.path.dirname(os.path.abspath(output_header)), exist_ok=True)
    with open(output_header, "w", encoding="utf-8") as f:
        f.write("#pragma once\n")
        f.write('#include "polar_canvas.h"\n\n')
        f.write(f"// Generated from: {os.path.basename(input_path)}\n")
        f.write(f"// Resolution: {angle_steps} angles x {num_rings} rings (hub_ratio={hub_ratio})\n")
        f.write(f"constexpr RGB {array_name}[ANGLE_STEPS][NUM_VIRTUAL_RINGS] = {{\n")

        for deg in range(angle_steps):
            row_entries = ", ".join(
                f"{{{polar_rgb[deg, r, 0]},{polar_rgb[deg, r, 1]},{polar_rgb[deg, r, 2]}}}"
                for r in range(num_rings)
            )
            comma = "," if deg < angle_steps - 1 else ""
            f.write(f"    {{{row_entries}}}{comma} // {deg} deg\n")

        f.write("};\n")

    print(f"Saved C++ header -> {output_header} (symbol: {array_name}, size: {angle_steps * num_rings * 3} bytes in Flash)")

    # Optional simulated preview image
    if preview_path:
        sim_size = 512
        sim = np.zeros((sim_size, sim_size, 3), dtype=np.uint8)
        sc = (sim_size - 1) / 2.0
        for y in range(sim_size):
            for x in range(sim_size):
                dx = x - sc
                dy = sc - y  # +Y is up (12 o'clock)
                dist = math.hypot(dx, dy) / sc
                if hub_ratio <= dist <= 1.0:
                    ang = int(round(math.degrees(math.atan2(dx, dy)))) % angle_steps
                    ring_f = (dist - hub_ratio) / (1.0 - hub_ratio) * (num_rings - 1)
                    ring_idx = max(0, min(num_rings - 1, int(round(ring_f))))
                    sim[y, x] = polar_rgb[ang, ring_idx]
        Image.fromarray(sim).save(preview_path)
        print(f"Saved simulated preview -> {preview_path}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Convert an image into a 360x32 Polar C++ header for POVdisc01.")
    parser.add_argument("input", help="Input image path (PNG, JPG, BMP, etc.)")
    parser.add_argument("-o", "--output", default="images/custom_image.h", help="Output .h header path")
    parser.add_argument("-n", "--name", default=None, help="C++ array variable name (default: derived from filename)")
    parser.add_argument("--hub-ratio", type=float, default=0.15, help="Center hub dead-zone ratio 0.0..0.5 (default: 0.15)")
    parser.add_argument("--rotate", type=float, default=0.0, help="Rotation offset in degrees (default: 0)")
    parser.add_argument("--gamma", type=float, default=2.2, help="LED gamma correction (default: 2.2)")
    parser.add_argument("--preview", default=None, help="Optional output PNG path to preview the polar mapping")

    args = parser.parse_args()
    convert_image_to_polar(
        input_path=args.input,
        output_header=args.output,
        array_name=args.name,
        hub_ratio=args.hub_ratio,
        rotation_offset_deg=args.rotate,
        gamma=args.gamma,
        preview_path=args.preview,
    )
