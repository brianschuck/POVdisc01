#pragma once
#include <cmath>
#include <cstdio>
#include "polar_canvas.h"

class UnitCircleScene {
public:
    static void render(uint32_t now_ms, PolarCanvas& canvas) {
        static float sin_lut[360];
        static float cos_lut[360];
        static bool lut_ready = false;
        if (!lut_ready) {
            for (int d = 0; d < 360; ++d) {
                float rad = d * 0.0174532925f;
                sin_lut[d] = sinf(rad);
                cos_lut[d] = cosf(rad);
            }
            lut_ready = true;
        }

        canvas.clear({0, 0, 0});

        constexpr float UNIT_R = 23.0f; // Rings 0..23 for unit circle; rings 25..31 for labels

        // 1. Reference Axes & Unit Circle Perimeter
        const RGB axis_col = {20, 20, 28};
        canvas.draw_spoke(0,   0, 23, 1, axis_col);
        canvas.draw_spoke(90,  0, 23, 1, axis_col);
        canvas.draw_spoke(180, 0, 23, 1, axis_col);
        canvas.draw_spoke(270, 0, 23, 1, axis_col);
        canvas.draw_ring(23, {28, 28, 42});

        // Landmark tick marks every 30° and 45°
        for (int a = 0; a < 360; a += 15) {
            if (a % 30 == 0 || a % 45 == 0) {
                int disc_deg = (90 - a + 360) % 360;
                canvas.set_pixel(disc_deg, 22, {75, 75, 100});
                canvas.set_pixel(disc_deg, 23, {120, 120, 150});
            }
        }

        // 2. Angle Selection (~36°/sec continuous sweep; replace with fixed int like '45' to freeze)
        int math_deg = static_cast<int>(now_ms * 0.036f) % 360;
        float cos_t = cos_lut[math_deg];
        float sin_t = sin_lut[math_deg];

        // 3. Fading Angular Sweep Trail (40°)
        // constexpr int TRAIL_DEG = 40;
        // for (int back = TRAIL_DEG; back >= 1; --back) {
        //     int t_math = (math_deg - back + 360) % 360;
        //     int t_disc = (90 - t_math + 360) % 360;
        //     float fade = 1.0f - (static_cast<float>(back) / TRAIL_DEG);
        //     fade *= fade;

        //     canvas.set_pixel(t_disc, 23, {
        //         0,
        //         static_cast<uint8_t>(170.0f * fade),
        //         static_cast<uint8_t>(100.0f * fade)
        //     });

        //     if (back < 20) {
        //         uint8_t wake = static_cast<uint8_t>(45.0f * fade);
        //         canvas.draw_spoke(t_disc, 2, 22, 1, {wake, wake, 0});
        //     }
        // }

        // 4. Right Triangle Legs (Color-matched to outer labels)
        const RGB cos_col = {0, 210, 255};   // Cyan: Horizontal cos(theta)
        const RGB sin_col = {255, 40, 140};  // Magenta: Vertical sin(theta)
        const RGB rad_col = {255, 240, 60};  // Yellow: Hypotenuse (Angle)

        // Horizontal Cosine leg along 90° (+X) or 270° (-X) spoke
        int cos_ring_end = static_cast<int>(fabsf(cos_t) * UNIT_R + 0.5f);
        if (cos_ring_end > 0) {
            int cos_spoke = (cos_t >= 0.0f) ? 90 : 270;
            canvas.draw_spoke(cos_spoke, 0, cos_ring_end, 1, cos_col);
        }

        // Vertical Sine leg
        for (int r = cos_ring_end; r <= 23; ++r) {
            if (r == 0) continue;
            float ratio = fabsf(cos_t) * UNIT_R / static_cast<float>(r);
            if (ratio > 1.0f) ratio = 1.0f;
            int offset_deg = static_cast<int>(acosf(ratio) * 57.2957795f + 0.5f);

            int alpha_math;
            if (cos_t >= 0.0f && sin_t >= 0.0f)      alpha_math = offset_deg;
            else if (cos_t < 0.0f && sin_t >= 0.0f)  alpha_math = 180 - offset_deg;
            else if (cos_t < 0.0f && sin_t < 0.0f)   alpha_math = 180 + offset_deg;
            else                                     alpha_math = (360 - offset_deg) % 360;

            int disc_deg = (90 - alpha_math + 360) % 360;
            canvas.set_pixel(disc_deg, r, sin_col);
        }

        // Active Radius Vector + Tip Dot
        int active_disc_deg = (90 - math_deg + 360) % 360;
        canvas.draw_spoke(active_disc_deg, 0, 23, 2, rad_col);
        canvas.set_pixel(active_disc_deg, 23, {255, 255, 255});

        // 5. Color-Coded Outer Readouts with Full Labels (Rings 25..31)
        static uint32_t last_text_ms = 0;
        static char deg_buf[12] = "DEG 0";
        static char cos_buf[12] = "COS +1.00";
        static char sin_buf[12] = "SIN +0.00";

        if (now_ms - last_text_ms >= 200) {
            last_text_ms = now_ms;
            snprintf(deg_buf, sizeof(deg_buf), "DEG %d", math_deg);
            snprintf(cos_buf, sizeof(cos_buf), "COS %+.2f", cos_t);
            snprintf(sin_buf, sizeof(sin_buf), "SIN %+.2f", sin_t);
        }

        // Top (0°): Angle in Yellow
        canvas.draw_arc_text(deg_buf, 0,   25, 2, 7, 1, rad_col, true);

        // Bottom-Left (235°): Cosine in Cyan
        canvas.draw_arc_text(cos_buf, 235, 25, 2, 7, 1, cos_col, false);

        // Bottom-Right (125°): Sine in Magenta
        canvas.draw_arc_text(sin_buf, 125, 25, 2, 7, 1, sin_col, false);
    }
};
