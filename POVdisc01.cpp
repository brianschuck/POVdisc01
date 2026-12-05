#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "hardware/gpio.h"
#include "hardware/timer.h"
#include "lwip/apps/sntp.h"
#include "lwip/ip_addr.h"
#include "wifi_creds.h"
#include "dotstar_driver.h"
#include "polar_canvas.h"
#include "scenes.h"
#include "hardware/sync.h"

constexpr uint ROW1_DATA = 2;
constexpr uint ROW1_CLK  = 3;
constexpr uint ROW2_DATA = 18;
constexpr uint ROW2_CLK  = 19;
constexpr uint HALL_PIN  = 5;
// Fine-tune mechanical angle between Row 1 and Row 2 (180.0f = exact opposite)
// Try 180.5f or 179.5f (or 0.25f steps) until vertical spokes & text edges are razor-straight!
constexpr float ROW2_ANGLE_OFFSET_DEG = 360.0f;


volatile uint32_t last_hall_us  = 0;
volatile uint32_t rev_period_us = 0;

void on_hall_trigger(uint gpio, uint32_t events) {
    if (gpio == HALL_PIN) {
        uint32_t now = time_us_32();
        uint32_t dt  = now - last_hall_us;
        if (dt > 2000) {
            if (last_hall_us != 0 && dt < 1000000) {
                // Smooth period (75% previous + 25% new) to eliminate Hall sensor trigger jitter
                if (rev_period_us == 0) {
                    rev_period_us = dt;
                } else {
                    rev_period_us = (rev_period_us * 3 + dt) / 4;
                }
            }
            last_hall_us = now;
        }
    }
}


volatile uint64_t ntp_base_epoch_sec = 0;
volatile uint64_t ntp_sync_us        = 0;

extern "C" void pico_set_system_time_from_sntp(unsigned long sec) {
    ntp_base_epoch_sec = static_cast<uint64_t>(sec);
    ntp_sync_us        = time_us_64();
}

uint64_t get_utc_epoch() {
    if (ntp_base_epoch_sec == 0) return 0;
    return ntp_base_epoch_sec + ((time_us_64() - ntp_sync_us) / 1000000ULL);
}

time_t utc_to_us_eastern(uint64_t utc_sec) {
    time_t est = static_cast<time_t>(utc_sec) - (5 * 3600);
    struct tm t{};
    gmtime_r(&est, &t);

    int m = t.tm_mon + 1, d = t.tm_mday, w = t.tm_wday, h = t.tm_hour;
    bool dst = (m > 3 && m < 11) ||
               (m == 3 && (d - w) >= 8 && (w != 0 || h >= 2)) ||
               (m == 11 && ((d - w) < 1 || ((d - w) <= 7 && w == 0 && h < 1)));
    return est + (dst ? 3600 : 0);
}

int main() {
    //stdio_init_all();

    DualDotStarDriver leds;
    leds.init(ROW1_DATA, ROW1_CLK, ROW2_DATA, ROW2_CLK);

    gpio_init(HALL_PIN);
    gpio_set_dir(HALL_PIN, GPIO_IN);
    gpio_pull_up(HALL_PIN);
    gpio_set_irq_enabled_with_callback(HALL_PIN, GPIO_IRQ_EDGE_FALL, true, &on_hall_trigger);

    leds.show_solid_status({255, 120, 0}); // Amber: connecting Wi-Fi

    static ip_addr_t ntp1, ntp2;
    ipaddr_aton("162.159.200.1", &ntp1);
    ipaddr_aton("129.6.15.28",   &ntp2);

    bool wifi_ok = false;
    bool wifi_active = false;
    if (cyw43_arch_init() == 0) {
        wifi_active = true;
        cyw43_arch_enable_sta_mode();
        for (int attempt = 0; attempt < 3 && !wifi_ok; ++attempt) {
            int err = cyw43_arch_wifi_connect_timeout_ms(WIFI_SSID, WIFI_PASS, CYW43_AUTH_WPA2_AES_PSK, 10000);
            if (err != 0) {
                err = cyw43_arch_wifi_connect_timeout_ms(WIFI_SSID, WIFI_PASS, CYW43_AUTH_WPA2_MIXED_PSK, 10000);
            }
            if (err == 0) { wifi_ok = true; break; }
            sleep_ms(500);
        }
        if (wifi_ok) {
            cyw43_arch_lwip_begin();
            sntp_setoperatingmode(SNTP_OPMODE_POLL);
            sntp_setserver(0, &ntp1);
            sntp_setserver(1, &ntp2);
            sntp_init();
            cyw43_arch_lwip_end();
        }
    }

    PolarCanvas canvas;
    SceneManager scenes;
    DisplayState state;
    RGB physical_rings[NUM_VIRTUAL_RINGS]{};
    int last_rendered_deg = -1;
    uint32_t last_time_update_ms = 0;

    while (true) {
        uint32_t irq_status = save_and_disable_interrupts();
        uint32_t hall_us    = last_hall_us;
        uint32_t period     = rev_period_us;
        uint32_t now_us     = time_us_32();
        restore_interrupts(irq_status);

        uint32_t elapsed = (now_us >= hall_us) ? (now_us - hall_us) : 0;
        uint32_t now_ms  = to_ms_since_boot(get_absolute_time());

        if (now_ms - last_time_update_ms >= 100) {
            last_time_update_ms = now_ms;
            uint64_t utc = get_utc_epoch();
            if (utc > 0) {
                time_t local = utc_to_us_eastern(utc);
                gmtime_r(&local, &state.local_time);
                state.time_valid = true;

                if (wifi_active) {
                    cyw43_arch_deinit();
                    wifi_active = false;
                }
            }
            if (period > 0 && period < 1000000) {
                state.rpm = 60000000UL / period;
            }
        }

        if (period > 0 && period < 500000 && elapsed < 500000) {
            // 720 half-degree calculation for 0.5° Row 2 alignment, triggered at 360 steps (84us/step)
            int cw_half1 = static_cast<int>(((elapsed % period) * 720ULL) / period);
            int deg1     = (359 - (cw_half1 / 2) + 360) % 360;

            if (deg1 != last_rendered_deg) {
                last_rendered_deg = deg1;

                // 360 = 180.0° | 361 = 180.5° | 359 = 179.5°
                constexpr int ROW2_HALF_DEG_OFFSET = 361;
                int cw_half2 = (cw_half1 + ROW2_HALF_DEG_OFFSET) % 720;
                int deg2     = (359 - (cw_half2 / 2) + 360) % 360;

                scenes.update(now_ms, deg1, state, canvas);
                canvas.sample_physical_blades(deg1, deg2, physical_rings);
                leds.show_interleaved(physical_rings, 18);
            }
        } else {
            if (state.time_valid) leds.show_solid_status({0, 255, 0});
            else if (wifi_ok)     leds.show_solid_status({0, 0, 255});
            else                  leds.show_solid_status({255, 0, 0});
            sleep_ms(50);
        }
    }
}
