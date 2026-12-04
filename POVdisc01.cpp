#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "hardware/gpio.h"
#include "hardware/timer.h"
#include "lwip/apps/sntp.h"
#include "lwip/ip_addr.h"
#include "wifi_creds.h"
#include <ctime>
#include <cstdio>
#include <cstring>
#include <cstdint>

// --- Pin Definitions ---
constexpr uint ROW1_DATA = 2;
constexpr uint ROW1_CLK  = 3;

constexpr uint ROW2_DATA = 18;
constexpr uint ROW2_CLK  = 19;

constexpr uint HALL_PIN  = 5;
constexpr int  NUM_LEDS  = 16;

// --- Hall Sensor Timing ---
volatile uint32_t last_hall_us  = 0;
volatile uint32_t rev_period_us = 0;

void on_hall_trigger(uint gpio, uint32_t events) {
    if (gpio == HALL_PIN) {
        uint32_t now = time_us_32();
        uint32_t dt  = now - last_hall_us;
        if (dt > 2000) {
            if (last_hall_us != 0 && dt < 1000000) {
                rev_period_us = dt;
            }
            last_hall_us = now;
        }
    }
}

// --- NTP Time Storage ---
volatile uint64_t ntp_base_epoch_sec = 0;
volatile uint64_t ntp_sync_us        = 0;

extern "C" void pico_set_system_time_from_sntp(unsigned long sec) {
    ntp_base_epoch_sec = static_cast<uint64_t>(sec);
    ntp_sync_us        = time_us_64();
}

uint64_t get_utc_epoch() {
    if (ntp_base_epoch_sec == 0) return 0;
    uint64_t elapsed_sec = (time_us_64() - ntp_sync_us) / 1000000ULL;
    return ntp_base_epoch_sec + elapsed_sec;
}

// Automatic US Eastern Time (EST = UTC-5, EDT = UTC-4)
time_t utc_to_us_eastern(uint64_t utc_sec) {
    time_t est = static_cast<time_t>(utc_sec) - (5 * 3600);
    struct tm t{};
    gmtime_r(&est, &t);

    int month = t.tm_mon + 1;
    int day   = t.tm_mday;
    int wday  = t.tm_wday;
    int hour  = t.tm_hour;

    bool is_dst = false;
    if (month > 3 && month < 11) {
        is_dst = true;
    } else if (month == 3) {
        int prev_sun = day - wday;
        if (prev_sun >= 8 && (wday != 0 || hour >= 2)) is_dst = true;
    } else if (month == 11) {
        int prev_sun = day - wday;
        if (prev_sun < 1 || (prev_sun <= 7 && wday == 0 && hour < 1)) is_dst = true;
    }

    return est + (is_dst ? 3600 : 0);
}

// --- 5x7 Font for Digits 0-9 and 'R','P','M',' ' ---
const uint8_t FONT_5X7[][5] = {
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // 9
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // R (10)
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // P (11)
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // M (12)
    {0x00, 0x00, 0x00, 0x00, 0x00}  // ' ' (13)
};

int char_to_font_idx(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c == 'R') return 10;
    if (c == 'P') return 11;
    if (c == 'M') return 12;
    return 13;
}

// --- DotStar Driver (Verified RBG Byte Order) ---
struct DotStarBus {
    uint clk_pin;
    uint data_pin;
};

void init_bus(const DotStarBus& bus) {
    gpio_init(bus.clk_pin);
    gpio_set_dir(bus.clk_pin, GPIO_OUT);
    gpio_put(bus.clk_pin, 0);

    gpio_init(bus.data_pin);
    gpio_set_dir(bus.data_pin, GPIO_OUT);
    gpio_put(bus.data_pin, 0);
}

inline void write_byte_fast(const DotStarBus& bus, uint8_t byte) {
    for (int i = 7; i >= 0; --i) {
        gpio_put(bus.data_pin, (byte >> i) & 1);
        gpio_put(bus.clk_pin, 1);
        gpio_put(bus.clk_pin, 0);
    }
}

void show_strip(const DotStarBus& bus, const uint8_t pixels[NUM_LEDS][3], uint8_t brightness = 14) {
    for (int i = 0; i < 4; ++i) write_byte_fast(bus, 0x00);

    uint8_t header = 0xE0 | (brightness & 0x1F);
    for (int i = 0; i < NUM_LEDS; ++i) {
        write_byte_fast(bus, header);
        write_byte_fast(bus, pixels[i][0]); // Red
        write_byte_fast(bus, pixels[i][2]); // Blue
        write_byte_fast(bus, pixels[i][1]); // Green
    }

    for (int i = 0; i < 4; ++i) write_byte_fast(bus, 0xFF);
}

void fill_strip(uint8_t buf[NUM_LEDS][3], uint8_t r, uint8_t g, uint8_t b) {
    for (int i = 0; i < NUM_LEDS; ++i) {
        buf[i][0] = r; buf[i][1] = g; buf[i][2] = b;
    }
}

// Render Analog Hands + Bottom Arc RPM Text ("1973 RPM")
void render_clock_and_rpm(uint8_t buf[NUM_LEDS][3], int deg, int sec_deg, int min_deg, int hour_deg, const char* rpm_str) {
    fill_strip(buf, 0, 0, 0);

    auto near_deg = [](int a, int b, int tol) {
        int diff = (a - b + 360) % 360;
        if (diff > 180) diff = 360 - diff;
        return diff <= tol;
    };

    // 1. Bottom Arc Text ("XXXX RPM") centered at 180° (6 o'clock)
    int len = static_cast<int>(strlen(rpm_str));
    int total_span_deg = len * 12;
    int start_deg = 180 + (total_span_deg / 2);
    int offset_from_start = start_deg - deg;

    if (offset_from_start >= 0 && offset_from_start < total_span_deg) {
        int slice = offset_from_start / 2;
        int char_pos = slice / 6;
        int col_in_char = slice % 6;

        if (char_pos < len && col_in_char < 5) {
            uint8_t col_bits = FONT_5X7[char_to_font_idx(rpm_str[char_pos])][col_in_char];
            for (int row = 0; row < 7; ++row) {
                if (col_bits & (1 << row)) {
                    int led_idx = 7 + row;
                    buf[led_idx][0] = 255;
                    buf[led_idx][1] = 160;
                    buf[led_idx][2] = 0;
                }
            }
        }
    }

    // 2. Outer Dial Ticks on LED 15 (12, 3, 6, 9 o'clock)
    if (near_deg(deg, 0, 2)) {
        buf[15][0] = 220; buf[15][1] = 220; buf[15][2] = 220;
    } else if (near_deg(deg, 90, 1) || near_deg(deg, 180, 1) || near_deg(deg, 270, 1)) {
        buf[15][0] = 80;  buf[15][1] = 80;  buf[15][2] = 80;
    }

    // 3. Clock Hands
    if (near_deg(deg, hour_deg, 4)) {
        for (int i = 0; i <= 7; ++i) { buf[i][0] = 255; buf[i][1] = 0; buf[i][2] = 0; }
    }
    if (near_deg(deg, min_deg, 3)) {
        for (int i = 0; i <= 11; ++i) { buf[i][0] = 0; buf[i][1] = 255; buf[i][2] = 0; }
    }
    if (near_deg(deg, sec_deg, 2)) {
        for (int i = 0; i <= 14; ++i) { buf[i][0] = 0; buf[i][1] = 0; buf[i][2] = 255; }
    }
}

int main() {
    stdio_init_all();

    DotStarBus row1 = {ROW1_CLK, ROW1_DATA};
    DotStarBus row2 = {ROW2_CLK, ROW2_DATA};
    init_bus(row1);
    init_bus(row2);

    gpio_init(HALL_PIN);
    gpio_set_dir(HALL_PIN, GPIO_IN);
    gpio_pull_up(HALL_PIN);
    gpio_set_irq_enabled_with_callback(HALL_PIN, GPIO_IRQ_EDGE_FALL, true, &on_hall_trigger);

    uint8_t buf1[NUM_LEDS][3] = {0};
    uint8_t buf2[NUM_LEDS][3] = {0};

    // Amber inner LED while connecting Wi-Fi
    buf1[0][0] = 255; buf1[0][1] = 120; buf1[0][2] = 0;
    show_strip(row1, buf1, 8);
    show_strip(row2, buf2, 8);

    // Static IP structs so lwIP always has valid pointers in memory
    static ip_addr_t ntp_primary;
    static ip_addr_t ntp_secondary;
    ipaddr_aton("162.159.200.1", &ntp_primary);   // Cloudflare NTP
    ipaddr_aton("129.6.15.28",   &ntp_secondary); // NIST NTP (Gaithersburg, MD)

    bool wifi_ok = false;
    if (cyw43_arch_init() == 0) {
        cyw43_arch_enable_sta_mode();

        for (int attempt = 0; attempt < 3 && !wifi_ok; ++attempt) {
            int err = cyw43_arch_wifi_connect_timeout_ms(
                WIFI_SSID, WIFI_PASS, CYW43_AUTH_WPA2_AES_PSK, 10000
            );
            if (err != 0) {
                err = cyw43_arch_wifi_connect_timeout_ms(
                    WIFI_SSID, WIFI_PASS, CYW43_AUTH_WPA2_MIXED_PSK, 10000
                );
            }
            if (err == 0) {
                wifi_ok = true;
                break;
            }
            sleep_ms(500);
        }
        // --- END NEW FOR LOOP ---

        if (wifi_ok) {
            cyw43_arch_lwip_begin();
            sntp_setoperatingmode(SNTP_OPMODE_POLL);
            sntp_setserver(0, &ntp_primary);
            sntp_setserver(1, &ntp_secondary);
            sntp_init();
            cyw43_arch_lwip_end();
        }
    }

    int sec_deg = 0, min_deg = 0, hour_deg = 0;
    char rpm_str[12] = "   0 RPM";
    uint32_t last_ui_calc_ms = 0;

    while (true) {
        uint32_t now_us  = time_us_32();
        uint32_t period  = rev_period_us;
        uint32_t elapsed = now_us - last_hall_us;

        uint32_t now_ms = to_ms_since_boot(get_absolute_time());
        if (now_ms - last_ui_calc_ms >= 100) {
            last_ui_calc_ms = now_ms;

            uint64_t utc = get_utc_epoch();
            if (utc > 0) {
                time_t local_sec = utc_to_us_eastern(utc);
                struct tm t{};
                gmtime_r(&local_sec, &t);

                sec_deg  = t.tm_sec * 6;
                min_deg  = (t.tm_min * 6) + (t.tm_sec / 10);
                hour_deg = ((t.tm_hour % 12) * 30) + (t.tm_min / 2);
            }

            if (period > 0 && period < 1000000) {
                uint32_t rpm = 60000000UL / period;
                if (rpm > 9999) rpm = 9999;
                snprintf(rpm_str, sizeof(rpm_str), "%4lu RPM", (unsigned long)rpm);
            }
        }

        if (period > 0 && period < 500000 && elapsed < (period * 2)) {
            // Counterclockwise spin fix: invert angle (359 - cw_deg) so text reads forward
            // and clock hands sweep clockwise!
            int cw_deg = static_cast<int>(((elapsed % period) * 360ULL) / period);
            int deg1   = (359 - cw_deg + 360) % 360;
            int deg2   = (deg1 + 180) % 360;

            render_clock_and_rpm(buf1, deg1, sec_deg, min_deg, hour_deg, rpm_str);
            render_clock_and_rpm(buf2, deg2, sec_deg, min_deg, hour_deg, rpm_str);

            show_strip(row1, buf1, 14);
            show_strip(row2, buf2, 14);
        } else {
            // Stationary Status Indicator on Center LED (Row 1, LED 0):
            // Green = NTP Synced | Blue = Wi-Fi OK, waiting for NTP | Red = Wi-Fi Failed
            fill_strip(buf1, 0, 0, 0);
            fill_strip(buf2, 0, 0, 0);
            if (get_utc_epoch() > 0) {
                buf1[0][0] = 0;   buf1[0][1] = 255; buf1[0][2] = 0;   // Green
            } else if (wifi_ok) {
                buf1[0][0] = 0;   buf1[0][1] = 0;   buf1[0][2] = 255; // Blue
            } else {
                buf1[0][0] = 255; buf1[0][1] = 0;   buf1[0][2] = 0;   // Red
            }
            show_strip(row1, buf1, 8);
            show_strip(row2, buf2, 8);
            sleep_ms(50);
        }
    }
}