#include "Bluetooth/bootsel_button.h"

#include "pico/flash.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"

#if PICO_RP2040
#define BOOTSEL_CS_BIT (1u << 1)
#else
#define BOOTSEL_CS_BIT SIO_GPIO_HI_IN_QSPI_CSN_BITS
#endif

// Runs from RAM with the other core locked out and interrupts off (flash_safe_execute),
// because flash can't be read while its chip select is overridden.
static void __no_inline_not_in_flash_func(read_bootsel)(void* param) {
    const uint cs_pin_index = 1;
    bool* pressed = (bool*)param;

    hw_write_masked(&ioqspi_hw->io[cs_pin_index].ctrl,
                    GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);

    for (volatile int i = 0; i < 1000; ++i) {
        // let the pin settle
    }

    *pressed = !(sio_hw->gpio_hi_in & BOOTSEL_CS_BIT);

    hw_write_masked(&ioqspi_hw->io[cs_pin_index].ctrl,
                    GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
}

bool bootsel_button_pressed(void) {
    bool pressed = false;
    if (flash_safe_execute(read_bootsel, &pressed, 5) != PICO_OK) {
        return false;
    }
    return pressed;
}
