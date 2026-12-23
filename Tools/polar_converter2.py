import argparse
import math
import os
import re
import cv2
import numpy as np
from PIL import Image


def sanitize_identifier(name: str) -> str:
    ident = re.sub(r"[^0-9a-zA-Z_]", "_", name)
    if ident and ident[0].isdigit():
        ident = "_" + ident
    return ident.upper() or "POLAR_IMAGE"


def enhance_for_pov(rgb_uint8: np.ndarray) -> np.ndarray:
    """
    Applies Nuka-Cola-style POV optimization:
    1. Unsharp mask to keep text & edges razor-sharp under rotational persistence.
    2. S-curve contrast stretch to eliminate muddy midtones / LED halation.
    3. Saturation boost so colors stay vivid against white highlights.
    """
    # 1. Edge sharpening (Unsharp Mask)
    blurred = cv2.GaussianBlur(rgb_uint8, (0, 0), sigmaX=2.0)
    sharpened = cv2.addWeighted(rgb_uint8, 1.6, blurred, -0.6, 0)

    # 2. Boost saturation in HSV space
    hsv = cv2.cvtColor(sharpened, cv2.COLOR_RGB2HSV).astype(np.float32)
    hsv[:, :, 1] = np.clip(hsv[:, :, 1] * 1.35, 0, 255)
    saturated = cv2.cvtColor(hsv.astype(np.uint8), cv2.COLOR_HSV2RGB)

    # 3. Contrast S-curve (pushes darks deeper, keeps bright whites crisp)
    lut = np.arange(256, dtype=np.float32) / 255.0
    # Smooth contrast curve centered around 0.5
    lut = np.where(
        lut < 0.5,
        0.5 * np.power(2.0 * lut, 1.35),
        1.0 - 0.5 * np.power(2.0 * (1.0 - lut), 1.35),
    )
    lut_u8 = np.round(np.clip(lut * 255.0, 0, 255)).astype(np.uint8)
    return cv2.LUT(saturated, lut_u8)


def detect_circle_center(rgb_uint8: np.ndarray):
    """
    Detects the primary circular feature in the image using Hough Circle Transform.
    Returns (cx, cy, radius) in pixel coordinates, or None if no circle is found.
    """
    h, w, _ = rgb_uint8.shape
    gray = cv2.cvtColor(rgb_uint8, cv2.COLOR_RGB2GRAY)
    gray = cv2.GaussianBlur(gray, (9, 9), 2)

    min_r = int(min(w, h) * 0.15)
    max_r = int(min(w, h) * 0.55)

    circles = cv2.HoughCircles(
        gray,
        cv2.HOUGH_GRADIENT,
        dp=1.2,
        minDist=min(w, h) * 0.25,
        param1=100,
        param2=30,
        minRadius=min_r,
        maxRadius=max_r,
    )

    if circles is not None:
        circles = np.round(circles[0, :]).astype("int")
        circles = sorted(circles, key=lambda c: c[2], reverse=True)
        cx, cy, r = circles[0]
        return float(cx), float(cy), float(r)

    return None


def detect_content_center(rgb_uint8: np.ndarray, threshold: int = 15):
    """
    Fallback: finds the bounding-box center of all non-black pixels.
    """
    gray = np.max(rgb_uint8, axis=2)
    ys, xs = np.where(gray > threshold)
    if len(xs) == 0:
        return None
    cx = (xs.min() + xs.max()) / 2.0
    cy = (ys.min() + ys.max()) / 2.0
    radius = max(xs.max() - xs.min(), ys.max() - ys.min()) / 2.0
    return float(cx), float(cy), float(radius)


def convert_image_to_polar(
    input_path: str,
    output_header: str,
    array_name: str = None,
    angle_steps: int = 360,
    num_rings: int = 32,
    hub_ratio: float = 0.0,
    rotation_offset_deg: float = 0.0,
    gamma: float = 2.2,
    auto_center: bool = False,
    offset_x: float = 0.0,
    offset_y: float = 0.0,
    fit_circle_radius: bool = False,
    pov_enhance: bool = False,
    preview_path: str = None,
):
    img = Image.open(input_path).convert("RGBA")

    # Composite transparent PNGs onto a pure black background (black = LEDs off)
    black_bg = Image.new("RGBA", img.size, (0, 0, 0, 255))
    img = Image.alpha_composite(black_bg, img).convert("RGB")

    w, h = img.size
    rgb_uint8 = np.asarray(img, dtype=np.uint8)

    # Default geometric center of the image
    cx = (w - 1) / 2.0
    cy = (h - 1) / 2.0
    max_radius = min(w, h) / 2.0

    if auto_center:
        detected = detect_circle_center(rgb_uint8)
        if detected is not None:
            cx, cy, det_r = detected
            print(f"[Auto-Center] Circle detected at ({cx:.1f}, {cy:.1f}), radius={det_r:.1f}px")
            if fit_circle_radius:
                max_radius = det_r
        else:
            fallback = detect_content_center(rgb_uint8)
            if fallback is not None:
                cx, cy, det_r = fallback
                print(f"[Auto-Center] No clean circle found; used content bounding box ({cx:.1f}, {cy:.1f})")
                if fit_circle_radius:
                    max_radius = det_r
            else:
                print("[Auto-Center] Could not detect features; using image center.")

    # Apply Nuka-style contrast/sharpness boost if requested
    if pov_enhance:
        rgb_uint8 = enhance_for_pov(rgb_uint8)
        print("[POV-Enhance] Applied edge sharpening, saturation boost, and S-curve contrast.")

    pixels = rgb_uint8.astype(np.float32) / 255.0

    # Apply any manual pixel nudges
    cx += offset_x
    cy += offset_y
    if offset_x != 0.0 or offset_y != 0.0:
        print(f"[Manual Offset] Adjusted center to ({cx:.1f}, {cy:.1f})")

    # Polar grid: [angle_steps][num_rings][3]
    polar_rgb = np.zeros((angle_steps, num_rings, 3), dtype=np.uint8)

    # 3x3 supersampling offsets within each (deg, ring) polar cell to prevent aliasing
    sub_offsets = (-0.33, 0.0, 0.33)

    for deg in range(angle_steps):
        for ring in range(num_rings):
            accum = np.zeros(3, dtype=np.float32)
            samples = 0

            for d_off in sub_offsets:
                theta = math.radians(deg + d_off + rotation_offset_deg)
                sin_t = math.sin(theta)
                cos_t = math.cos(theta)

                for r_off in sub_offsets:
                    r_idx = max(0.0, min(float(num_rings - 1), ring + r_off))
                    norm_r = hub_ratio + (1.0 - hub_ratio) * (r_idx / float(num_rings - 1))
                    r_px = norm_r * (max_radius - 1.0)

                    px = int(round(cx + r_px * sin_t))
                    py = int(round(cy - r_px * cos_t))

                    if 0 <= px < w and 0 <= py < h:
                        accum += pixels[py, px]
                    samples += 1

            avg_rgb = accum / float(samples)
            corrected = np.power(np.clip(avg_rgb, 0.0, 1.0), gamma) * 255.0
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
        f.write(f"// Center: ({cx:.1f}, {cy:.1f}), Max Radius: {max_radius:.1f}px\n")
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

    print(f"Saved C++ header -> {output_header} (symbol: {array_name})")

    # Optional simulated preview image
    if preview_path:
        sim_size = 512
        sim = np.zeros((sim_size, sim_size, 3), dtype=np.uint8)
        sc = (sim_size - 1) / 2.0
        for y in range(sim_size):
            for x in range(sim_size):
                dx = x - sc
                dy = sc - y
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
    parser.add_argument("--hub-ratio", type=float, default=0.0, help="Center hub dead-zone ratio 0.0..0.5 (default: 0.0)")
    parser.add_argument("--rotate", type=float, default=0.0, help="Rotation offset in degrees (default: 0)")
    parser.add_argument("--gamma", type=float, default=2.2, help="LED gamma correction (default: 2.2)")
    parser.add_argument("--auto-center", action="store_true", help="Automatically detect circular center via OpenCV")
    parser.add_argument("--fit-radius", action="store_true", help="Scale outer LED ring to match detected circle radius")
    parser.add_argument("--pov-enhance", action="store_true", help="Boost sharpness, saturation, and contrast for POV LEDs")
    parser.add_argument("--offset-x", type=float, default=0.0, help="Manual horizontal center shift in pixels (+right, -left)")
    parser.add_argument("--offset-y", type=float, default=0.0, help="Manual vertical center shift in pixels (+down, -up)")
    parser.add_argument("--preview", default=None, help="Optional output PNG path to preview the polar mapping")

    args = parser.parse_args()
    convert_image_to_polar(
        input_path=args.input,
        output_header=args.output,
        array_name=args.name,
        hub_ratio=args.hub_ratio,
        rotation_offset_deg=args.rotate,
        gamma=args.gamma,
        auto_center=args.auto_center,
        offset_x=args.offset_x,
        offset_y=args.offset_y,
        fit_circle_radius=args.fit_radius,
        pov_enhance=args.pov_enhance,
        preview_path=args.preview,
        )
