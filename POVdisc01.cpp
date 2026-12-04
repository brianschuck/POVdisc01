#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"

constexpr uint HALL_PIN = 5;

int main() {
    stdio_init_all();

    // Initialize Wi-Fi chip to control the Pico W onboard LED
    if (cyw43_arch_init()) {
        return -1;
    }

    // Configure GPIO 5 as input with internal pull-up
    // (Most Hall switches are open-drain and pull LOW when a magnet is near)
    gpio_init(HALL_PIN);
    gpio_set_dir(HALL_PIN, GPIO_IN);
    gpio_pull_up(HALL_PIN);

    while (true) {
        // Active-low: gpio_get() is 0 (false) when magnet triggers the sensor
        bool magnet_detected = !gpio_get(HALL_PIN);

        // Turn onboard LED ON when magnet is present, OFF otherwise
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, magnet_detected);

        sleep_ms(10);
    }
}
