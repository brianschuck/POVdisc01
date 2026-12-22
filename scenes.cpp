#include "scenes.h"
#include <cstdio>

// --- 1. Include your converted polar image headers here ---
#include "images/eagle2.h"
#include "images/flyers.h"
#include "images/phils.h"
#include "images/vt.h"
#include "images/nuka.h"
#include "images/ow.h"
#include "images/mortalk.h"
#include "unit_circle_scene.h"
//#include  "images/moon.h"
#include  "images/usmc.h"
#include "solar_system_scene.h"
// #include "images/second_pic.h"
// #include "images/third_pic.h"


namespace {
    // Use 'const' instead of 'constexpr' so linker-resolved image pointers compile cleanly
    const PlaylistItem PLAYLIST[] = {
        { SlideType::ANALOG_CLOCK,  nullptr,              6000 }, // 8s Analog Clock
        { SlideType::DIGITAL_CLOCK, nullptr,              6000 }, // 8s Digital Clock
        { SlideType::IMAGE,         EAGLE2_IMAGE,           6000 }, // 6s Eagle
        { SlideType::UNIT_CIRCLE,   nullptr,              18000 },
        { SlideType::IMAGE,         VT_IMAGE,        6000 }, // 6s Vault-Tec Gear
        { SlideType::IMAGE,         FLYERS_IMAGE,        6000 }, // 6s Flyers
        { SlideType::SOLAR_SYSTEM,  nullptr,              15000 },
        { SlideType::IMAGE,         NUKA_IMAGE,        6000 }, // 6s Nuka-Cola Cap
        { SlideType::IMAGE,         PHILS_IMAGE,        6000 }, // 6s Phils
        { SlideType::IMAGE,         OW_IMAGE,        6000 }, // 6s Overwatch
        { SlideType::IMAGE,         MORTALK_IMAGE,        6000 }, // 6s Mortal Kombat
        //{ SlideType::IMAGE,         MOON_IMAGE,        6000 }, // 6s Moon
        { SlideType::IMAGE,         USMC_IMAGE,        6000 }, // 6s USMC
    };

    constexpr int NUM_SLIDES = sizeof(PLAYLIST) / sizeof(PLAYLIST[0]);

    uint32_t calc_total_cycle_ms() {
        uint32_t sum = 0;
        for (int i = 0; i < NUM_SLIDES; ++i) {
            sum += PLAYLIST[i].duration_ms;
        }
        return sum;
    }

    const uint32_t TOTAL_CYCLE_MS = calc_total_cycle_ms();
}


void SceneManager::update(uint32_t now_ms, int current_deg, const DisplayState& state, PolarCanvas& canvas) {
    (void)current_deg;

    // Find which slide in PLAYLIST[] corresponds to now_ms, AND how long it's been running
    uint32_t cycle_pos = now_ms % TOTAL_CYCLE_MS;
    uint32_t slide_start_accum = 0;
    int slide_idx = 0;

    for (int i = 0; i < NUM_SLIDES; ++i) {
        if (cycle_pos < slide_start_accum + PLAYLIST[i].duration_ms) {
            slide_idx = i;
            break;
        }
        slide_start_accum += PLAYLIST[i].duration_ms;
    }

    uint32_t slide_elapsed_ms = cycle_pos - slide_start_accum;

    const PlaylistItem& current = PLAYLIST[slide_idx];
    bool slide_changed = (slide_idx != last_slide_idx_);
    last_slide_idx_ = slide_idx;

    // 1. Static Images
    if (current.type == SlideType::IMAGE) {
        if (slide_changed && current.image_data != nullptr) {
            render_image(current.image_data, canvas);
        }
        return;
    }

    // 2. Solar System (5s spin + 7s locked on live planetary positions)
    if (current.type == SlideType::SOLAR_SYSTEM) {
        if (slide_changed || (now_ms - last_anim_ms_) >= 33) {
            last_anim_ms_ = now_ms;
            SolarSystemScene::render(slide_elapsed_ms, state, canvas);
        }
        return;
    }

    // 3. Unit Circle
    if (current.type == SlideType::UNIT_CIRCLE) {
        if (slide_changed || (now_ms - last_anim_ms_) >= 33) {
            last_anim_ms_ = now_ms;
            UnitCircleScene::render(now_ms, canvas);
        }
        return;
    }

    // 4. Clock Slides (redraw once per second)
    int sec = state.time_valid ? state.local_time.tm_sec : -1;
    if (slide_changed || sec != last_sec_) {
        last_sec_ = sec;
        if (current.type == SlideType::ANALOG_CLOCK) {
            render_analog_clock(state, canvas);
        } else {
            render_digital_clock(state, canvas);
        }
    }
}


void SceneManager::render_image(const RGB (*img)[NUM_VIRTUAL_RINGS], PolarCanvas& canvas) {
    for (int deg = 0; deg < 360; ++deg) {
        for (int ring = 0; ring < NUM_VIRTUAL_RINGS; ++ring) {
            canvas.set_pixel(deg, ring, img[deg][ring]);
        }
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


// void SceneManager::render_gallery_image(PolarCanvas& canvas) {
//     if (NUM_GALLERY_IMAGES == 0) {
//         canvas.clear();
//         return;
//     }
//     canvas.blit_polar_image(GALLERY_IMAGES[gallery_index_]);
// }
