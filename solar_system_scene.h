#pragma once
#include <cmath>
#include <ctime>
#include "polar_canvas.h"
#include "scenes.h"

class SolarSystemScene {
public:
    // slide_elapsed_ms: time elapsed since this 12-second slide began (0 .. 12000 ms)
    static void render(uint32_t slide_elapsed_ms, const DisplayState& state, PolarCanvas& canvas) {
        canvas.clear({0, 0, 0});

        // 1. Central Sun (Rings 0..3) with subtle warm corona glow
        canvas.draw_ring(0, {255, 240, 140});
        canvas.draw_ring(1, {255, 190, 30});
        canvas.draw_ring(2, {255, 110, 0});
        canvas.draw_ring(3, {90,  25,  0});

        // 2. Compute Days Since J2000.0 (Jan 1, 2000 12:00 UTC) from NTP time
        double d_j2000 = calc_days_since_j2000(state);

        // 3. Planet Definitions (Spaced across all 32 rings: 6 .. 31)
        struct Planet {
            int ring;           // Virtual ring index (0..31)
            int size_deg;       // Angular width in degrees
            RGB color;          // Planet RGB color
            int anim_laps;      // Extra revolutions during the 5s spin
            double L0;          // Mean longitude at J2000 (deg)
            double L_rate;      // Mean motion (deg/day)
            double e;           // Orbital eccentricity
            double w_bar;       // Longitude of perihelion (deg)
            bool has_rings;     // Draw Saturn's rings
            bool has_moon;      // Draw Earth's Moon
        };

        constexpr Planet PLANETS[] = {
            // Ring, Width, Color,           Laps, L0,       L_rate,      e,      w_bar,   Rings, Moon
            {  6,    2,     {175, 165, 155}, 5,    252.251,  4.09233445,  0.2056,  77.456, false, false }, // Mercury
            {  9,    3,     {255, 210, 110}, 4,    181.979,  1.60213034,  0.0068, 131.564, false, false }, // Venus
            { 12,    3,     { 30, 140, 255}, 3,    100.466,  0.98560912,  0.0167, 102.937, false, true  }, // Earth
            { 15,    2,     {255,  65,  30}, 2,    355.433,  0.52403295,  0.0934, 336.060, false, false }, // Mars
            { 20,    5,     {240, 175, 115}, 1,     34.351,  0.08309121,  0.0485,  14.331, false, false }, // Jupiter
            { 25,    4,     {235, 200, 130}, 1,     50.077,  0.03345965,  0.0555,  93.057, true,  false }, // Saturn
            { 28,    3,     { 90, 235, 245}, 1,    314.055,  0.01173129,  0.0463, 173.005, false, false }, // Uranus
            { 31,    3,     { 50,  95, 255}, 1,    304.349,  0.00598103,  0.0090,  48.124, false, false }, // Neptune
        };

        // 4. Ease-Out Animation Envelope (0..5000 ms = spin & decelerate; >=5000 ms = locked)
        constexpr uint32_t SPIN_DURATION_MS = 6000;
        bool is_locked = (slide_elapsed_ms >= SPIN_DURATION_MS);
        float progress = is_locked ? 1.0f : (static_cast<float>(slide_elapsed_ms) / SPIN_DURATION_MS);

        // Cubic ease-out: fast start, smooth deceleration into exact target position
        float inv = 1.0f - progress;
        float ease = 1.0f - (inv * inv * inv);
        float remaining_frac = 1.0f - ease; // Goes from 1.0 down to 0.0

        // 5. Render Each Orbit Track & Planet
        for (const auto& p : PLANETS) {
            // Faint circular orbit guide track
            canvas.draw_ring(p.ring, {14, 16, 22});

            // True heliocentric ecliptic longitude (0° = Vernal Equinox / Right, CCW)
            double true_math_deg = calc_heliocentric_deg(d_j2000, p.L0, p.L_rate, p.e, p.w_bar);

            // Offset backwards by (anim_laps * 360 * remaining_frac) so at t=5s offset == 0
            double anim_math_deg = true_math_deg - (p.anim_laps * 360.0 * remaining_frac);
            int math_deg = normalize_deg(anim_math_deg);
            int disc_deg = math_to_disc_deg(math_deg);

            // Subtle orbital wake while spinning
            if (!is_locked) {
                int trail_len = static_cast<int>(18.0f * remaining_frac) + 4;
                for (int b = 1; b <= trail_len; ++b) {
                    float fade = 1.0f - (static_cast<float>(b) / (trail_len + 1));
                    fade *= fade * 0.45f;
                    int t_disc = math_to_disc_deg((math_deg - b + 360) % 360);
                    canvas.set_pixel(t_disc, p.ring, {
                        static_cast<uint8_t>(p.color.r * fade),
                        static_cast<uint8_t>(p.color.g * fade),
                        static_cast<uint8_t>(p.color.b * fade)
                    });
                }
            }

            // Draw Saturn's rings (1 ring inward + 1 ring outward across a wider arc)
            if (p.has_rings) {
                RGB ring_col = {160, 140, 105};
                for (int d = -4; d <= 4; ++d) {
                    int deg = (disc_deg + d + 360) % 360;
                    canvas.set_pixel(deg, p.ring - 1, ring_col);
                    canvas.set_pixel(deg, p.ring + 1, ring_col);
                }
            }

            // Draw Planet Body (radial thickness + angular width so it looks round)
            int half_w = p.size_deg / 2;
            for (int d = -half_w; d <= half_w; ++d) {
                int deg = (disc_deg + d + 360) % 360;
                canvas.set_pixel(deg, p.ring, p.color);
                if (p.size_deg >= 3 && d == 0) {
                    // Slight vertical thickness for larger planets
                    if (p.ring > 0) canvas.set_pixel(deg, p.ring - 1, p.color);
                    if (p.ring + 1 < NUM_VIRTUAL_RINGS) canvas.set_pixel(deg, p.ring + 1, p.color);
                }
            }

            // Brief bright highlight pulse right as planets lock onto real positions (5.0s..5.4s)
            if (is_locked && slide_elapsed_ms < (SPIN_DURATION_MS + 400)) {
                canvas.set_pixel(disc_deg, p.ring, {255, 255, 255});
            }

                        // Draw Earth's Moon orbiting closely around Earth (epicycle around Earth's position)
            if (p.has_moon) {
                constexpr double DEG2RAD = 0.017453292519943295;
                constexpr double RAD2DEG = 57.29577951308232;

                // Earth's current angle & Cartesian coordinates (in ring units)
                double earth_rad = anim_math_deg * DEG2RAD;
                double ex = p.ring * cos(earth_rad);
                double ey = p.ring * sin(earth_rad);

                // Moon's angle around Earth (~13.176 deg/day; spins 12x during the 5s animation)
                double M_moon = (134.963 + 13.064993 * d_j2000) * DEG2RAD;
                double true_moon_lon = 218.316 + (13.176396 * d_j2000) + 6.289 * sin(M_moon);

                double moon_angle_deg = normalize_deg(true_moon_lon - (12.0 * 360.0 * remaining_frac));
                double moon_rad = moon_angle_deg * DEG2RAD;

                // Orbit radius of 2.2 virtual rings around Earth (keeps clear of Venus at 9 & Mars at 15)
                constexpr double MOON_ORBIT_R = 2.2;
                double mx = ex + MOON_ORBIT_R * cos(moon_rad);
                double my = ey + MOON_ORBIT_R * sin(moon_rad);

                // Convert Moon's resulting (mx, my) back to polar (ring, disc_deg)
                int moon_ring = static_cast<int>(sqrt(mx * mx + my * my) + 0.5);
                if (moon_ring >= 0 && moon_ring < NUM_VIRTUAL_RINGS) {
                    int moon_math_deg = normalize_deg(atan2(my, mx) * RAD2DEG);
                    int moon_disc_deg = math_to_disc_deg(moon_math_deg);
                    canvas.set_pixel(moon_disc_deg, moon_ring, {220, 225, 235});
                }
            }

        }
    }

private:
    static int normalize_deg(double deg) {
        double m = fmod(deg, 360.0);
        if (m < 0.0) m += 360.0;
        return static_cast<int>(m + 0.5) % 360;
    }

    // Converts heliocentric ecliptic longitude (0°=Right, CCW) to disc angle (0°=Top, CW)
    static int math_to_disc_deg(int math_deg) {
        return (90 - (math_deg % 360) + 360) % 360;
    }

    // Computes days since J2000.0 (2000-01-01 12:00:00 UTC)
    static double calc_days_since_j2000(const DisplayState& state) {
        if (!state.time_valid) {
            // Fallback to Dec 21, 2026 (~9851.5 days since J2000) if Wi-Fi/NTP hasn't synced yet
            return 9851.5;
        }
        int y = state.local_time.tm_year + 1900;
        int m = state.local_time.tm_mon + 1;
        int d = state.local_time.tm_mday;

        // Standard Gregorian to Julian Day Number formula
        int a = (14 - m) / 12;
        int y_adj = y + 4800 - a;
        int m_adj = m + 12 * a - 3;
        long jdn = d + (153 * m_adj + 2) / 5 + 365 * y_adj + y_adj / 4 - y_adj / 100 + y_adj / 400 - 32045;

        double frac_day = (state.local_time.tm_hour + (state.local_time.tm_min / 60.0)) / 24.0;
        return (static_cast<double>(jdn) - 2451545.0) + (frac_day - 0.5);
    }

    // Solves Kepler's first-order equation of center for heliocentric longitude
    static double calc_heliocentric_deg(double d, double L0, double L_rate, double e, double w_bar) {
        constexpr double DEG2RAD = 0.017453292519943295;
        constexpr double RAD2DEG = 57.29577951308232;

        double L = fmod(L0 + L_rate * d, 360.0);
        if (L < 0.0) L += 360.0;

        double M = (L - w_bar) * DEG2RAD;
        // Equation of center (accurate to < 0.5 deg for all 8 planets)
        double eq_center = (2.0 * e * sin(M) + 1.25 * e * e * sin(2.0 * M)) * RAD2DEG;
        return L + eq_center;
    }
};
