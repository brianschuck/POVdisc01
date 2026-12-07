#pragma once
#include <cstdint>
#include "pico/stdlib.h"

constexpr int NUM_LEDS_PER_ROW = 16;
constexpr int NUM_VIRTUAL_RINGS = 32;

struct RGB {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

class DualDotStarDriver {
public:
    void init(uint r1_data, uint r1_clk, uint r2_data, uint r2_clk);
    // Sends ring 0,2,4... to Row 1 and ring 1,3,5... to Row 2 simultaneously via DMA
    //void show_interleaved(const RGB rings[NUM_VIRTUAL_RINGS], uint8_t brightness = 14);
    void show_interleaved(const RGB rings[NUM_VIRTUAL_RINGS], uint8_t brightness = 14, uint32_t row2_delay_us = 0);

    void show_solid_status(RGB row1_led0);

private:
    uint sm1_ = 0;
    uint sm2_ = 1;
    int dma1_ = -1;
    int dma2_ = -1;
    // 1 Start word + 16 LED words + 1 End word = 18 words per strip
    uint32_t tx_buf1_[18]{};
    uint32_t tx_buf2_[18]{};

    uint32_t pack_rbg(RGB c, uint8_t brightness) const;
};
