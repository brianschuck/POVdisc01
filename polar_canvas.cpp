#include "polar_canvas.h"
#include <cstring>

// Compact 5x7 font covering '0'-'9', 'A'-'Z', ':', '/', '-', ' '
static const uint8_t FONT5X7[][5] = {
    {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46}, // 0-2
    {0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39}, // 3-5
    {0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},{0x36,0x49,0x49,0x49,0x36}, // 6-8
    {0x06,0x49,0x49,0x29,0x1E},                                                     // 9
    {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22}, // A-C
    {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01}, // D-F
    {0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00}, // G-I
    {0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40}, // J-L
    {0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E}, // M-O
    {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46}, // P-R
    {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F}, // S-U
    {0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63}, // V-X
    {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},                         // Y-Z
    {0x00,0x36,0x36,0x00,0x00},{0x20,0x10,0x08,0x04,0x02},{0x08,0x08,0x08,0x08,0x08}, // : / -
    {0x00,0x00,0x00,0x00,0x00}                                                      // Space (39)
};

static int glyph_index(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return 10 + (c - 'A');
    if (c >= 'a' && c <= 'z') return 10 + (c - 'a');
    if (c == ':') return 36;
    if (c == '/') return 37;
    if (c == '-') return 38;
    return 39;
}

void PolarCanvas::clear(RGB color) {
    if (color.r == 0 && color.g == 0 && color.b == 0) {
        std::memset(grid_, 0, sizeof(grid_));
    } else {
        for (int d = 0; d < ANGLE_STEPS; ++d)
            for (int r = 0; r < NUM_VIRTUAL_RINGS; ++r)
                grid_[d][r] = color;
    }
}


void PolarCanvas::set_pixel(int deg, int ring, RGB color) {
    if (ring < 0 || ring >= NUM_VIRTUAL_RINGS) return;
    int d = (deg % ANGLE_STEPS + ANGLE_STEPS) % ANGLE_STEPS;
    grid_[d][ring] = color;
}

void PolarCanvas::draw_spoke(int deg, int r_start, int r_end, int width_deg, RGB color) {
    int half = width_deg / 2;
    for (int offset = -half; offset <= half; ++offset) {
        for (int r = r_start; r <= r_end; ++r) {
            set_pixel(deg + offset, r, color);
        }
    }
}

void PolarCanvas::draw_ring(int ring, RGB color) {
    for (int d = 0; d < ANGLE_STEPS; ++d) {
        set_pixel(d, ring, color);
    }
}

void PolarCanvas::draw_arc_text(const char* text, int center_deg, int inner_ring,
                                int deg_per_col, int height_rings, int char_gap_cols,
                                RGB color, bool top_arc) {
    int len = static_cast<int>(strlen(text));
    if (len == 0 || height_rings <= 0) return;

    int stride_cols = 5 + char_gap_cols;
    int total_cols  = len * stride_cols - char_gap_cols;
    int total_span  = total_cols * deg_per_col;

    // Top arc reads clockwise (increasing angle); bottom arc reads counterclockwise (decreasing angle)
    int start_deg = top_arc ? (center_deg - total_span / 2) : (center_deg + total_span / 2);
    int dir = top_arc ? 1 : -1;

    int cursor = 0;
    for (int i = 0; i < len; ++i) {
        int idx = glyph_index(text[i]);
        for (int col = 0; col < 5; ++col) {
            uint8_t bits = FONT5X7[idx][col];
            for (int step = 0; step < deg_per_col; ++step) {
                int deg = start_deg + dir * (cursor * deg_per_col + step);
                for (int h = 0; h < height_rings; ++h) {
                    int font_row = (h * 7) / height_rings;
                    if (bits & (1 << font_row)) {
                        int ring = top_arc
                            ? (inner_ring + (height_rings - 1 - h))
                            : (inner_ring + h);
                        set_pixel(deg, ring, color);
                    }
                }
            }
            cursor++;
        }
        cursor += char_gap_cols;
    }
}



void PolarCanvas::blit_polar_image(const RGB image[ANGLE_STEPS][NUM_VIRTUAL_RINGS]) {
    memcpy(grid_, image, sizeof(grid_));
}

void PolarCanvas::sample_physical_blades(int deg1, int deg2, RGB out_rings[NUM_VIRTUAL_RINGS]) const {
    int d1 = (deg1 % ANGLE_STEPS + ANGLE_STEPS) % ANGLE_STEPS;
    int d2 = (deg2 % ANGLE_STEPS + ANGLE_STEPS) % ANGLE_STEPS;

    for (int i = 0; i < NUM_LEDS_PER_ROW; ++i) {
        out_rings[i * 2]     = grid_[d1][i * 2];     // Row 1 (even virtual rings)
        out_rings[i * 2 + 1] = grid_[d2][i * 2 + 1]; // Row 2 (odd virtual rings)
    }
}

