#include "scenes.h"
#include <cstdio>
#include "images/eagle2.h"

constexpr uint32_t SCENE_DURATION_MS = 10000; // Rotate scene every 10 seconds
constexpr int NUM_SCENES = 3;

void SceneManager::update(uint32_t now_ms, int current_deg, const DisplayState& state, PolarCanvas& canvas) {
    if (now_ms - last_switch_ms_ >= SCENE_DURATION_MS) {
        last_switch_ms_ = now_ms;
        current_scene_ = (current_scene_ + 1) % NUM_SCENES;
    }

    // Only redraw right when passing 0° (index pulse) so we never tear mid-text!
    if (current_deg > 2) return;

    if (current_scene_ == 0 || current_scene_ == 1) {
        // Static clock scenes only need to redraw once per second (or on scene switch)
        if (current_scene_ == last_rendered_scene_ && state.local_time.tm_sec == last_rendered_sec_) {
            return;
        }
        last_rendered_scene_ = current_scene_;
        last_rendered_sec_   = state.local_time.tm_sec;

        if (current_scene_ == 0) render_analog_clock(state, canvas);
        else                     render_digital_clock(state, canvas);
    } else {
        // Animated scene (Scene 2): update once per revolution at 0°
        if (now_ms - last_anim_ms_ < 30) return;
        last_anim_ms_ = now_ms;
        last_rendered_scene_ = current_scene_;
        render_custom_image_demo(now_ms, canvas);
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

    // 12 and 6 dial numerals
    canvas.draw_arc_text("12", 0, 14, 2, {180, 180, 255}, true);
    canvas.draw_arc_text("6", 180, 14, 2, {180, 180, 255}, false);

    int sec_deg  = state.time_valid ? (state.local_time.tm_sec * 6) : 0;
    int min_deg  = state.time_valid ? (state.local_time.tm_min * 6 + state.local_time.tm_sec / 10) : 0;
    int hour_deg = state.time_valid ? ((state.local_time.tm_hour % 12) * 30 + state.local_time.tm_min / 2) : 0;

    // Hands drawn across 32 virtual rings
    canvas.draw_spoke(hour_deg, 0, 16, 5, {255, 0, 0});   // Hour (Red)
    canvas.draw_spoke(min_deg,  0, 24, 3, {0, 255, 0});   // Minute (Green)
    canvas.draw_spoke(sec_deg,  0, 29, 1, {0, 120, 255}); // Second (Blue, razor-thin 1°)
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

    snprintf(rpm_buf, sizeof(rpm_buf), "%4lu RPM", (unsigned long)state.rpm);

    // Top arc: Time (Cyan) | Inner/Mid arc: Date (Green) | Bottom arc: RPM (Amber)
    canvas.draw_arc_text(time_buf, 0,   16, 2, {0, 220, 255}, true);
    canvas.draw_arc_text(date_buf, 0,    2, 2, {80, 255, 100}, true);
    canvas.draw_arc_text(rpm_buf,  180, 14, 2, {255, 160, 0}, false);
}

void SceneManager::render_custom_image_demo(uint32_t now_ms, PolarCanvas& canvas) {
    // Placeholder showcasing all 32 virtual rings — replace with canvas.blit_polar_image(MY_IMAGE) later!
    // canvas.clear();
    // int shift = (now_ms / 40) % 360;
    // for (int r = 0; r < NUM_VIRTUAL_RINGS; ++r) {
    //     int deg = (r * 11 + shift) % 360;
    //     uint8_t red   = static_cast<uint8_t>((r * 8) & 0xFF);
    //     uint8_t green = static_cast<uint8_t>((255 - r * 8) & 0xFF);
    //     uint8_t blue  = static_cast<uint8_t>(((r * 16) + 80) & 0xFF);
    //     canvas.draw_spoke(deg, r, r, 12, {red, green, blue});
    // }

    canvas.blit_polar_image(EAGLE2_IMAGE);

}
