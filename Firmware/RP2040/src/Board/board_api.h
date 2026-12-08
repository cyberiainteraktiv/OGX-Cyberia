#ifndef _OGXM_BOARD_API_H_
#define _OGXM_BOARD_API_H_

#include <cstdint>
#include <string>

namespace board_api {
    void init_board();
    void init_bluetooth();
    void reboot();
    void set_led(bool state);
    // RGB LED color; boards with a plain LED light it for any non-zero color
    void set_led_rgb(uint8_t r, uint8_t g, uint8_t b);
    uint32_t ms_since_boot();

    namespace usb {
        bool host_connected();
        void disconnect_all();
    }
}

#endif // _OGXM_BOARD_API_H_