#include "scenes.h"
#include <cstdio>

// --- 1. Include your converted polar image headers here ---
#include "images/eagle2.h"
#include "images/flyers.h"
#include "images/phils.h"
// #include "images/second_pic.h"
// #include "images/third_pic.h"

// Type alias for a pointer to a 360x32 Polar Image in Flash
using PolarImagePtr = const RGB (*)[NUM_VIRTUAL_RINGS];

// --- 2. Add each image array name to this list ---
static constexpr PolarImagePtr GALLERY_IMAGES[] = {
    EAGLE2_IMAGE,
    FLYERS_IMAGE,
    PHILS_IMAGE,
    // SECOND_PIC_IMAGE,
    // THIRD_PIC_IMAGE,
};

static constexpr size_t NUM_GALLERY_IMAGES = sizeof(GALLERY_IMAGES) / sizeof(GALLERY_IMAGES[0]);
static constexpr uint32_t SCENE_DURATION_MS = 10000; // 10 seconds per scene
static constexpr int NUM_SCENES = 3; // 0: Analog, 1: Digital+Date+RPM, 2: Image Gallery

void SceneManager::update(uint32_t now_ms, int current_deg, const DisplayState& state, PolarCanvas& canvas) {
    if (now_ms - last_switch_ms_ >= SCENE_DURATION_MS) {
        last_switch_ms_ = now_ms;

        // Advance to next gallery image each time we leave the image scene
        if (current_scene_ == 2 && NUM_GALLERY_IMAGES > 0) {
            gallery_index_ = (gallery_index_ + 1) % NUM_GALLERY_IMAGES;
        }

        current_scene_ = (current_scene_ + 1) % NUM_SCENES;
    }

    // Only redraw right at the 0-degree index mark to prevent mid-spin flicker
    if (current_deg > 2) return;

    if (current_scene_ == 0 || current_scene_ == 1) {
        if (current_scene_ == last_rendered_scene_ && state.local_time.tm_sec == last_rendered_sec_) {
            return;
        }
        last_rendered_scene_ = current_scene_;
        last_rendered_sec_   = state.local_time.tm_sec;

        if (current_scene_ == 0) render_analog_clock(state, canvas);
        else                     render_digital_clock(state, canvas);
    } else {
        // Only blit when entering Scene 2 or when gallery_index_ changes
        if (current_scene_ == last_rendered_scene_ && static_cast<int>(gallery_index_) == last_rendered_gallery_idx_) {
            return;
        }
        last_rendered_scene_       = current_scene_;
        last_rendered_gallery_idx_ = static_cast<int>(gallery_index_);
        render_gallery_image(canvas);
    }
}

void SceneManager::render_analog_clock(const DisplayState& state, PolarCanvas& canvas) {
    canvas.clear();

    // Outer 32nd ring border + 5-minute tick marks
    canvas.draw_ring(31, {15, 15, 25});
    for (int m = 0; m < 60; ++m) {
        int deg = m * 6;
        if (m % 15 == 0) {
            canvas.draw_spoke(deg, 27, 31, 2, {200, 200, 200});
        } else if (m % 5 == 0) {
            canvas.draw_spoke(deg, 29, 31, 1, {90, 90, 90});
        }
    }

    // 10-ring-tall 12 and 6 dial numerals
    canvas.draw_arc_text("12", 0,   16, 3, 10, 2, {180, 180, 255}, true);
    canvas.draw_arc_text("6",  180, 16, 3, 10, 2, {180, 180, 255}, false);

    int sec_deg  = state.time_valid ? (state.local_time.tm_sec * 6) : 0;
    int min_deg  = state.time_valid ? (state.local_time.tm_min * 6 + state.local_time.tm_sec / 10) : 0;
    int hour_deg = state.time_valid ? ((state.local_time.tm_hour % 12) * 30 + state.local_time.tm_min / 2) : 0;

    canvas.draw_spoke(hour_deg, 0, 16, 5, {255, 0, 0});   // Hour (Red)
    canvas.draw_spoke(min_deg,  0, 24, 3, {0, 255, 0});   // Minute (Green)
    canvas.draw_spoke(sec_deg,  0, 29, 1, {0, 120, 255}); // Second (Blue)
}

void SceneManager::render_digital_clock(const DisplayState& state, PolarCanvas& canvas) {
    canvas.clear();
    canvas.draw_ring(31, {0, 40, 80});

    char time_buf[16];
    char date_buf[16];
    char rpm_buf[16];

    if (state.time_valid) {
        int hr12 = state.local_time.tm_hour % 12;
        if (hr12 == 0) hr12 = 12;
        snprintf(time_buf, sizeof(time_buf), "%02d:%02d:%02d",
                 hr12, state.local_time.tm_min, state.local_time.tm_sec);
        snprintf(date_buf, sizeof(date_buf), "%02d-%02d-%02d",
                 state.local_time.tm_mon + 1, state.local_time.tm_mday, (state.local_time.tm_year + 1900) % 100);
    } else {
        snprintf(time_buf, sizeof(time_buf), "--:--:--");
        snprintf(date_buf, sizeof(date_buf), "SYNCING");
    }

    snprintf(rpm_buf, sizeof(rpm_buf), "%lu RPM", (unsigned long)state.rpm);

    // Top outer arc (rings 19..29): Time (Cyan) — 11 rings tall, 3°/col, 2-col gap
    canvas.draw_arc_text(time_buf, 0,   19, 3, 11, 2, {0, 220, 255}, true);

    // Top inner arc (rings 9..15): Date (Green) — 7 rings tall, 4°/col, 2-col gap
    canvas.draw_arc_text(date_buf, 0,    9, 4,  7, 2, {80, 255, 100}, true);

    // Bottom outer arc (rings 18..28): RPM (Amber) — 11 rings tall, 3°/col, 2-col gap
    canvas.draw_arc_text(rpm_buf,  180, 18, 3, 11, 2, {255, 160, 0}, false);
}


void SceneManager::render_gallery_image(PolarCanvas& canvas) {
    if (NUM_GALLERY_IMAGES == 0) {
        canvas.clear();
        return;
    }
    canvas.blit_polar_image(GALLERY_IMAGES[gallery_index_]);
}
