#pragma once
#include "polar_canvas.h"
#include <ctime>

struct DisplayState {
    struct tm local_time{};
    bool time_valid = false;
    uint32_t rpm = 0;
};

class SceneManager {
public:
    void update(uint32_t now_ms, int current_deg, const DisplayState& state, PolarCanvas& canvas);

private:
    int current_scene_ = 0;
    int last_rendered_scene_ = -1;
    int last_rendered_sec_ = -1;
    uint32_t last_switch_ms_ = 0;
    uint32_t last_anim_ms_ = 0;

    void render_analog_clock(const DisplayState& state, PolarCanvas& canvas);
    void render_digital_clock(const DisplayState& state, PolarCanvas& canvas);
    void render_custom_image_demo(uint32_t now_ms, PolarCanvas& canvas);
};
