#ifndef _ROCKBAND_HOST_H_
#define _ROCKBAND_HOST_H_

#include <cstdint>

#include "tusb.h"

#include "USBHost/HostDriver/HostDriver.h"

// Host driver for Harmonix / Guitar Hero PS3 + Wii instruments (wired USB HID):
//   RB_GUITAR  - Rock Band guitars (PS3 12BA:0200, Wii 1BAD:0004 / 1BAD:3010)
//   GH_GUITAR  - Guitar Hero guitars (PS3 12BA:0100)
//   KEYBOARD   - Rock Band 3 keyboard (Wii 1BAD:3330, PS3 12BA:2330)
//
// All of these use a PS3-style 27 byte report with no report ID.
//
// Guitar -> PadIn convention (used by the XInput guitar output mode):
//   A=green B=red X=blue Y=yellow LB=orange, L3=solo flag, RB=tilt (digital),
//   dpad up/down=strum, joystick_rx=whammy (-32768..32767), trigger_l=pickup switch,
//   analog[0]=tilt (0 / 255)
// Keyboard -> PadIn convention (only meaningful for the XInput keyboard output mode):
//   packed exactly as the Xbox 360 keyboard report (see XInputKeyboard.cpp)
class RockBandHost : public HostDriver
{
public:
    enum class Variant : uint8_t { RB_GUITAR, GH_GUITAR, KEYBOARD };

    RockBandHost(uint8_t idx, Variant variant)
        : HostDriver(idx), variant_(variant) {}

    void initialize(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report_desc, uint16_t desc_len) override;
    void process_report(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report, uint16_t len) override;
    bool send_feedback(Gamepad& gamepad, uint8_t address, uint8_t instance) override;

private:
    Variant variant_;
    uint8_t report_offset_{0};   // 1 if the device's descriptor uses a Report ID
    uint8_t prev_[27]{};
    uint8_t prev_len_{0};

    // PS3 keyboard "enable" feature report (Wii keyboard doesn't need it)
    tusb_control_request_t enable_request_{};
    uint8_t enable_buf_[41]{};

    void process_guitar(Gamepad& gamepad, const uint8_t* r, uint16_t len);
    void process_keyboard(Gamepad& gamepad, const uint8_t* r, uint16_t len);
};

#endif // _ROCKBAND_HOST_H_
