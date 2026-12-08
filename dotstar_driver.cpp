#include "dotstar_driver.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "dotstar.pio.h"

void DualDotStarDriver::init(uint r1_data, uint r1_clk, uint r2_data, uint r2_clk) {
    PIO pio = pio0;
    uint offset = pio_add_program(pio, &dotstar_program);

    sm1_ = 0;
    sm2_ = 1;
    // 125 MHz / 2.0 / 4 cycles per bit = 15.625 MHz SPI clock
    dotstar_program_init(pio, sm1_, offset, r1_data, r1_clk, 2.0f);
    dotstar_program_init(pio, sm2_, offset, r2_data, r2_clk, 2.0f);

    dma1_ = dma_claim_unused_channel(true);
    dma2_ = dma_claim_unused_channel(true);

    dma_channel_config c1 = dma_channel_get_default_config(dma1_);
    channel_config_set_transfer_data_size(&c1, DMA_SIZE_32);
    channel_config_set_read_increment(&c1, true);
    channel_config_set_write_increment(&c1, false);
    channel_config_set_dreq(&c1, pio_get_dreq(pio, sm1_, true));
    dma_channel_configure(dma1_, &c1, &pio->txf[sm1_], tx_buf1_, 18, false);

    dma_channel_config c2 = dma_channel_get_default_config(dma2_);
    channel_config_set_transfer_data_size(&c2, DMA_SIZE_32);
    channel_config_set_read_increment(&c2, true);
    channel_config_set_write_increment(&c2, false);
    channel_config_set_dreq(&c2, pio_get_dreq(pio, sm2_, true));
    dma_channel_configure(dma2_, &c2, &pio->txf[sm2_], tx_buf2_, 18, false);
}

uint32_t DualDotStarDriver::pack_rbg(RGB c, uint8_t brightness) const {
    uint32_t header = 0xE0 | (brightness & 0x1F);
    // Verified wire order: Header, Red, Blue, Green
    return (header << 24) | (uint32_t(c.r) << 16) | (uint32_t(c.b) << 8) | uint32_t(c.g);
}

namespace {
    // Integer scale (0..256) from ring 0 (center) to ring 31 (outer edge).
    // TUNE THESE NUMBERS: 64 = 25% brightness at center, ramping smoothly to 256 (100%) at outer rim.
    constexpr uint16_t RING_SCALE[NUM_VIRTUAL_RINGS] = {
         20,  32,  76,  82,  89,  95, 101, 107,
        114, 120, 126, 132, 138, 145, 151, 157,
        163, 169, 176, 182, 188, 194, 200, 207,
        213, 219, 225, 231, 238, 244, 250, 256
    };

    inline RGB scale_rgb(RGB c, uint16_t scale) {
        return {
            static_cast<uint8_t>((c.r * scale) >> 8),
            static_cast<uint8_t>((c.g * scale) >> 8),
            static_cast<uint8_t>((c.b * scale) >> 8)
        };
    }
}


void DualDotStarDriver::show_interleaved(const RGB rings[NUM_VIRTUAL_RINGS], uint8_t brightness, uint32_t row2_delay_us) {
    dma_channel_wait_for_finish_blocking(dma1_);
    dma_channel_wait_for_finish_blocking(dma2_);

    tx_buf1_[0] = 0x00000000;
    tx_buf2_[0] = 0x00000000;

    for (int i = 0; i < NUM_LEDS_PER_ROW; ++i) {
        int r1 = i * 2;
        int r2 = i * 2 + 1;
        tx_buf1_[i + 1] = pack_rbg(scale_rgb(rings[r1], RING_SCALE[r1]), brightness);
        tx_buf2_[i + 1] = pack_rbg(scale_rgb(rings[r2], RING_SCALE[r2]), brightness);
    }


    tx_buf1_[17] = 0xFFFFFFFF;
    tx_buf2_[17] = 0xFFFFFFFF;

    // 1. Fire Row 1 immediately at deg1
    dma_channel_set_read_addr(dma1_, tx_buf1_, true);

    // 2. Fire Row 2 exactly 0.5° later (e.g., ~42 µs)
    if (row2_delay_us > 0) {
        busy_wait_us_32(row2_delay_us);
    }
    dma_channel_set_read_addr(dma2_, tx_buf2_, true);
}



void DualDotStarDriver::show_solid_status(RGB row1_led0) {
    RGB rings[NUM_VIRTUAL_RINGS]{};
    rings[0] = row1_led0;
    show_interleaved(rings, 8);
}
