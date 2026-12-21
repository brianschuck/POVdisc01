#pragma once

#include <cstdint>
#include <ctime>
#include "polar_canvas.h"

struct DisplayState {
    struct tm local_time{};
    bool time_valid = false;
    uint32_t rpm = 0;
};

enum class SlideType {
    ANALOG_CLOCK,
    DIGITAL_CLOCK,
    UNIT_CIRCLE,
    SOLAR_SYSTEM,
    IMAGE
};

struct PlaylistItem {
    SlideType type;
    const RGB (*image_data)[NUM_VIRTUAL_RINGS]; // 2D [360][32] image array pointer
    uint32_t duration_ms;
};

class SceneManager {
public:
    void update(uint32_t now_ms, int current_deg, const DisplayState& state, PolarCanvas& canvas);

private:
    void render_analog_clock(const DisplayState& state, PolarCanvas& canvas);
    void render_digital_clock(const DisplayState& state, PolarCanvas& canvas);
    void render_image(const RGB (*img)[NUM_VIRTUAL_RINGS], PolarCanvas& canvas);

    uint32_t last_anim_ms_ = 0;
    int last_slide_idx_ = -1;
    int last_sec_ = -1;
};

