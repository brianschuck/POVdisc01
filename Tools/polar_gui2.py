import math
import os
import tkinter as tk
from tkinter import filedialog
import numpy as np
from PIL import Image, ImageTk
from polar_converter2 import (
    convert_image_to_polar,
    detect_circle_center,
    detect_content_center,
    enhance_for_pov,
    sanitize_identifier,
)

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.dirname(TOOLS_DIR)
IMAGES_DIR = os.path.join(PROJECT_ROOT, "images")
PREVIEWS_DIR = os.path.join(TOOLS_DIR, "previews")

try:
    from tkinterdnd2 import DND_FILES, TkinterDnD
    HAS_DND = True
except ImportError:
    HAS_DND = False


class PolarConverterApp:
    def __init__(self, root):
        self.root = root
        self.root.title("POVdisc01 - Polar Image Converter")
        self.root.geometry("560x820")
        self.root.resizable(False, False)
        self.root.configure(bg="#1e1e1e")

        self.selected_file = None
        self.preview_photo = None
        self._preview_job = None
        self._cached_rgb = None
        self._detected_circle = None

        drop_text = (
            "Drag & Drop an Image Here\n(or Click to Browse PNG / JPG / BMP)"
            if HAS_DND
            else "Click Here to Select an Image\n(PNG / JPG / BMP - or run: py -m pip install tkinterdnd2)"
        )
        self.drop_label = tk.Label(
            root,
            text=drop_text,
            bg="#2d2d30",
            fg="#e0e0e0",
            font=("Segoe UI", 11, "bold"),
            relief="ridge",
            bd=2,
            height=3,
            cursor="hand2",
        )
        self.drop_label.pack(fill="x", padx=20, pady=(14, 8))
        self.drop_label.bind("<Button-1>", lambda e: self.browse_file())

        if HAS_DND:
            self.drop_label.drop_target_register(DND_FILES)
            self.drop_label.dnd_bind("<<Drop>>", self.on_drop)

        form = tk.Frame(root, bg="#1e1e1e")
        form.pack(fill="x", padx=20, pady=4)

        # Row 0: C++ Array Name
        tk.Label(form, text="C++ Array Name:", bg="#1e1e1e", fg="#cccccc").grid(row=0, column=0, sticky="w", pady=4)
        self.name_var = tk.StringVar(value="CUSTOM_IMAGE")
        tk.Entry(form, textvariable=self.name_var, width=30, bg="#2d2d30", fg="#ffffff", insertbackground="white").grid(
            row=0, column=1, sticky="w", padx=8
        )

        # Row 1: Centering Operation Mode
        tk.Label(form, text="Centering Mode:", bg="#1e1e1e", fg="#cccccc").grid(row=1, column=0, sticky="nw", pady=6)
        mode_frame = tk.Frame(form, bg="#1e1e1e")
        mode_frame.grid(row=1, column=1, sticky="w", padx=8, pady=4)

        self.center_mode_var = tk.StringVar(value="auto_center")
        modes = [
            ("Image Center", "none"),
            ("Auto Circle", "auto_center"),
            ("Auto + Fit Radius", "auto_fit"),
        ]
        for text, val in modes:
            tk.Radiobutton(
                mode_frame,
                text=text,
                variable=self.center_mode_var,
                value=val,
                bg="#1e1e1e",
                fg="#e0e0e0",
                selectcolor="#2d2d30",
                activebackground="#1e1e1e",
                activeforeground="#ffffff",
                command=self.schedule_live_preview,
            ).pack(side="left", padx=(0, 8))

        # Row 2: Manual X/Y Nudge Buttons
        tk.Label(form, text="Center Nudge (px):", bg="#1e1e1e", fg="#cccccc").grid(row=2, column=0, sticky="w", pady=4)
        nudge_frame = tk.Frame(form, bg="#1e1e1e")
        nudge_frame.grid(row=2, column=1, sticky="w", padx=8, pady=4)

        self.offset_x_var = tk.DoubleVar(value=0.0)
        self.offset_y_var = tk.DoubleVar(value=0.0)

        btn_style = {
            "bg": "#2d2d30",
            "fg": "#ffffff",
            "relief": "flat",
            "padx": 6,
            "pady": 2,
            "cursor": "hand2",
        }
        tk.Button(nudge_frame, text="? -5", command=lambda: self.nudge(-5, 0), **btn_style).pack(side="left", padx=1)
        tk.Button(nudge_frame, text="? -1", command=lambda: self.nudge(-1, 0), **btn_style).pack(side="left", padx=1)
        tk.Button(nudge_frame, text="+1 ?", command=lambda: self.nudge(1, 0), **btn_style).pack(side="left", padx=1)
        tk.Button(nudge_frame, text="+5 ?", command=lambda: self.nudge(5, 0), **btn_style).pack(side="left", padx=(1, 8))

        tk.Button(nudge_frame, text="? -1", command=lambda: self.nudge(0, -1), **btn_style).pack(side="left", padx=1)
        tk.Button(nudge_frame, text="? +1", command=lambda: self.nudge(0, 1), **btn_style).pack(side="left", padx=(1, 8))

        tk.Button(nudge_frame, text="Reset", command=self.reset_nudge, **btn_style).pack(side="left")

        self.nudge_label = tk.Label(form, text="Offset: X=0, Y=0 px", bg="#1e1e1e", fg="#9cdcfe", font=("Segoe UI", 9))
        self.nudge_label.grid(row=3, column=1, sticky="w", padx=8)

        # Row 4: Hub Ratio
        tk.Label(form, text="Center Hub Ratio:", bg="#1e1e1e", fg="#cccccc").grid(row=4, column=0, sticky="w", pady=4)
        self.hub_var = tk.DoubleVar(value=0.15)
        tk.Scale(
            form,
            from_=0.0,
            to=0.40,
            resolution=0.01,
            orient="horizontal",
            variable=self.hub_var,
            length=230,
            bg="#1e1e1e",
            fg="#cccccc",
            highlightthickness=0,
            command=lambda _: self.schedule_live_preview(),
        ).grid(row=4, column=1, sticky="w", padx=8)

        # Row 5: Rotation Offset
        tk.Label(form, text="Rotation Offset (deg):", bg="#1e1e1e", fg="#cccccc").grid(row=5, column=0, sticky="w", pady=4)
        self.rot_var = tk.DoubleVar(value=0.0)
        tk.Scale(
            form,
            from_=-180,
            to=180,
            resolution=1,
            orient="horizontal",
            variable=self.rot_var,
            length=230,
            bg="#1e1e1e",
            fg="#cccccc",
            highlightthickness=0,
            command=lambda _: self.schedule_live_preview(),
        ).grid(row=5, column=1, sticky="w", padx=8)
        
             # Row 6: POV Enhance Toggle (Nuka-Cola sharpness & contrast boost)
        self.enhance_var = tk.BooleanVar(value=True)
        tk.Checkbutton(
            form,
            text="POV Enhance (Sharpen + Contrast + Anti-Bleed)",
            variable=self.enhance_var,
            bg="#1e1e1e",
            fg="#9cdcfe",
            selectcolor="#2d2d30",
            activebackground="#1e1e1e",
            activeforeground="#ffffff",
            command=self.schedule_live_preview,
        ).grid(row=6, column=1, sticky="w", padx=8, pady=4)


        # Preview Box
        self.preview_frame = tk.Frame(root, bg="#111111", width=220, height=220)
        self.preview_frame.pack_propagate(False)
        self.preview_frame.pack(pady=10)

        self.preview_canvas = tk.Label(self.preview_frame, bg="#111111", text="Polar Preview", fg="#666666")
        self.preview_canvas.pack(expand=True, fill="both")

        # Convert Button
        self.convert_btn = tk.Button(
            root,
            text="Convert & Save to images/ Folder",
            command=self.run_conversion,
            bg="#0e639c",
            fg="white",
            font=("Segoe UI", 11, "bold"),
            relief="flat",
            padx=16,
            pady=8,
            cursor="hand2",
            state="disabled",
        )
        self.convert_btn.pack(pady=(6, 8))

        self.status_var = tk.StringVar(value="Ready.")
        tk.Label(root, textvariable=self.status_var, bg="#1e1e1e", fg="#8cdcfe", wraplength=520).pack(pady=(0, 10))

    def nudge(self, dx, dy):
        self.offset_x_var.set(self.offset_x_var.get() + dx)
        self.offset_y_var.set(self.offset_y_var.get() + dy)
        self.nudge_label.config(text=f"Offset: X={int(self.offset_x_var.get())}, Y={int(self.offset_y_var.get())} px")
        self.schedule_live_preview()

    def reset_nudge(self):
        self.offset_x_var.set(0.0)
        self.offset_y_var.set(0.0)
        self.nudge_label.config(text="Offset: X=0, Y=0 px")
        self.schedule_live_preview()

    def on_drop(self, event):
        path = event.data.strip()
        if path.startswith("{") and path.endswith("}"):
            path = path[1:-1]
        self.load_file(path)

    def browse_file(self):
        path = filedialog.askopenfilename(
            initialdir=TOOLS_DIR,
            title="Select Image to Convert",
            filetypes=[("Image Files", "*.png *.jpg *.jpeg *.bmp *.gif *.webp"), ("All Files", "*.*")],
        )
        if path:
            self.load_file(path)

    def load_file(self, path):
        if not os.path.isfile(path):
            return
        self.selected_file = path
        base = os.path.splitext(os.path.basename(path))[0]
        self.name_var.set(sanitize_identifier(base) + "_IMAGE")
        self.drop_label.config(text=f"Loaded: {os.path.basename(path)}\n(Drop another or click to change)")
        self.convert_btn.config(state="normal")
        self.reset_nudge()

        # Load and cache image + run circle detection once
        img = Image.open(self.selected_file).convert("RGBA")
        black_bg = Image.new("RGBA", img.size, (0, 0, 0, 255))
        img = Image.alpha_composite(black_bg, img).convert("RGB")
        self._cached_rgb = np.asarray(img, dtype=np.uint8)

        detected = detect_circle_center(self._cached_rgb)
        if detected is None:
            detected = detect_content_center(self._cached_rgb)
        self._detected_circle = detected

        if detected:
            self.status_var.set(
                f"Detected circle center at ({detected[0]:.1f}, {detected[1]:.1f}), r={detected[2]:.1f}px."
            )
        else:
            self.status_var.set("No circle detected; using image center. Adjust nudge/sliders if needed.")

        self.update_live_preview()

    def schedule_live_preview(self):
        if not self.selected_file:
            return
        if self._preview_job is not None:
            self.root.after_cancel(self._preview_job)
        self._preview_job = self.root.after(100, self.update_live_preview)

    def update_live_preview(self):
        if self._cached_rgb is None:
            return
        try:
            rgb_uint8 = self._cached_rgb
            h, w, _ = rgb_uint8.shape
            rgb_uint8 = self._cached_rgb
            if self.enhance_var.get():
                rgb_uint8 = enhance_for_pov(rgb_uint8)
            h, w, _ = rgb_uint8.shape
            pixels = rgb_uint8.astype(np.float32) / 255.0

            cx = (w - 1) / 2.0
            cy = (h - 1) / 2.0
            max_r = min(w, h) / 2.0

            mode = self.center_mode_var.get()
            if mode in ("auto_center", "auto_fit") and self._detected_circle is not None:
                cx, cy, det_r = self._detected_circle
                if mode == "auto_fit":
                    max_r = det_r

            cx += self.offset_x_var.get()
            cy += self.offset_y_var.get()

            angle_steps, num_rings = 360, 32
            hub_ratio = self.hub_var.get()
            rot_deg = self.rot_var.get()

            polar = np.zeros((angle_steps, num_rings, 3), dtype=np.uint8)
            for deg in range(angle_steps):
                theta = math.radians(deg + rot_deg)
                sin_t, cos_t = math.sin(theta), math.cos(theta)
                for r in range(num_rings):
                    norm_r = hub_ratio + (1.0 - hub_ratio) * (r / float(num_rings - 1))
                    r_px = norm_r * (max_r - 1.0)
                    px = int(round(cx + r_px * sin_t))
                    py = int(round(cy - r_px * cos_t))
                    if 0 <= px < w and 0 <= py < h:
                        polar[deg, r] = np.round(
                            np.power(np.clip(pixels[py, px], 0.0, 1.0), 2.2) * 255.0
                        ).astype(np.uint8)

            sim_size = 220
            yy, xx = np.mgrid[0:sim_size, 0:sim_size]
            sc = (sim_size - 1) / 2.0
            dx = xx - sc
            dy = sc - yy
            dist = np.hypot(dx, dy) / sc
            mask = (dist >= hub_ratio) & (dist <= 1.0)

            ang = np.round(np.degrees(np.arctan2(dx, dy))).astype(int) % angle_steps
            ring_f = (dist - hub_ratio) / max(1e-5, (1.0 - hub_ratio)) * (num_rings - 1)
            ring_idx = np.clip(np.round(ring_f).astype(int), 0, num_rings - 1)

            sim = np.zeros((sim_size, sim_size, 3), dtype=np.uint8)
            sim[mask] = polar[ang[mask], ring_idx[mask]]

            pil_preview = Image.fromarray(sim)
            self.preview_photo = ImageTk.PhotoImage(pil_preview)
            self.preview_canvas.config(image=self.preview_photo, text="")
        except Exception as exc:
            self.status_var.set(f"Preview error: {exc}")

    def run_conversion(self):
        if not self.selected_file:
            return

        array_name = sanitize_identifier(self.name_var.get())
        self.name_var.set(array_name)

        base = os.path.splitext(os.path.basename(self.selected_file))[0].lower()
        out_header = os.path.join(IMAGES_DIR, f"{base}.h")
        out_preview = os.path.join(PREVIEWS_DIR, f"{base}_preview.png")
        os.makedirs(PREVIEWS_DIR, exist_ok=True)

        mode = self.center_mode_var.get()
        use_auto = mode in ("auto_center", "auto_fit")
        use_fit = mode == "auto_fit"

        try:
            convert_image_to_polar(
                input_path=self.selected_file,
                output_header=out_header,
                array_name=array_name,
                hub_ratio=self.hub_var.get(),
                rotation_offset_deg=self.rot_var.get(),
                auto_center=use_auto,
                fit_circle_radius=use_fit,
                pov_enhance=self.enhance_var.get(),
                offset_x=self.offset_x_var.get(),
                offset_y=self.offset_y_var.get(),
                preview_path=out_preview,
            )
            self.status_var.set(f"Saved {base}.h & preview! Include \"images/{base}.h\" in scenes.cpp.")
        except Exception as exc:
            self.status_var.set(f"Conversion error: {exc}")


if __name__ == "__main__":
    root = TkinterDnD.Tk() if HAS_DND else tk.Tk()
    app = PolarConverterApp(root)
    root.mainloop()

