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

void DualDotStarDriver::show_interleaved(const RGB rings[NUM_VIRTUAL_RINGS], uint8_t brightness) {
    dma_channel_wait_for_finish_blocking(dma1_);
    dma_channel_wait_for_finish_blocking(dma2_);

    tx_buf1_[0] = 0x00000000;
    tx_buf2_[0] = 0x00000000;

    // Radial brightness gain: scales inner ring (0) down to ~35% and outer ring (31) to 100%
    // Adjust MIN_GAIN (0.25f to 0.50f) to match your center hub diameter
    constexpr float MIN_GAIN = 0.35f;

    auto scale_ring = [&](RGB c, int ring_idx) -> RGB {
        float t = static_cast<float>(ring_idx) / (NUM_VIRTUAL_RINGS - 1);
        float gain = MIN_GAIN + (1.0f - MIN_GAIN) * t;
        return {
            static_cast<uint8_t>(c.r * gain),
            static_cast<uint8_t>(c.g * gain),
            static_cast<uint8_t>(c.b * gain)
        };
    };

    for (int i = 0; i < NUM_LEDS_PER_ROW; ++i) {
        int r1_idx = i * 2;
        int r2_idx = i * 2 + 1;

        tx_buf1_[i + 1] = pack_rbg(scale_ring(rings[r1_idx], r1_idx), brightness);
        tx_buf2_[i + 1] = pack_rbg(scale_ring(rings[r2_idx], r2_idx), brightness);
    }

    tx_buf1_[17] = 0xFFFFFFFF;
    tx_buf2_[17] = 0xFFFFFFFF;

    dma_channel_set_read_addr(dma1_, tx_buf1_, true);
    dma_channel_set_read_addr(dma2_, tx_buf2_, true);
}


void DualDotStarDriver::show_solid_status(RGB row1_led0) {
    RGB rings[NUM_VIRTUAL_RINGS]{};
    rings[0] = row1_led0;
    show_interleaved(rings, 8);
}
