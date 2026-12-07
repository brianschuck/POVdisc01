#pragma once
#include "dotstar_driver.h"

constexpr int ANGLE_STEPS = 360;

class PolarCanvas {
public:
    void clear(RGB color = {0, 0, 0});
    void set_pixel(int deg, int ring, RGB color);
    void draw_spoke(int deg, int r_start, int r_end, int width_deg, RGB color);
    void draw_ring(int ring, RGB color);

    // height_rings: exact radial height in virtual rings (e.g. 7 for inner text, 11 for outer text)
    // char_gap_cols: column spacing between characters (2 recommended for readability)
    void draw_arc_text(const char* text, int center_deg, int inner_ring,
                       int deg_per_col, int height_rings, int char_gap_cols,
                       RGB color, bool top_arc);

    // Copies a 32x360 image buffer directly into the canvas (for future custom images)
    void blit_polar_image(const RGB image[ANGLE_STEPS][NUM_VIRTUAL_RINGS]);

    // Samples even rings at deg1 and odd rings at (deg1 + 180) % 360
    //void sample_physical_blades(int deg1, RGB out_rings[NUM_VIRTUAL_RINGS]) const;
        // Samples Row 1 (even rings) at deg1 and Row 2 (odd rings) at deg2 independently
    void sample_physical_blades(int deg1, int deg2, RGB out_rings[NUM_VIRTUAL_RINGS]) const;


private:
    RGB grid_[ANGLE_STEPS][NUM_VIRTUAL_RINGS]{};
};
