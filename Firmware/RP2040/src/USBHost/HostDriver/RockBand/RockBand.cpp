#include <cstring>
#include <algorithm>

#include "host/usbh.h"
#include "class/hid/hid_host.h"

#include "USBHost/HostDriver/RockBand/RockBand.h"

namespace {
    // PS3-style report byte 0
    constexpr uint8_t B0_SQUARE   = 1u << 0;
    constexpr uint8_t B0_CROSS    = 1u << 1;
    constexpr uint8_t B0_CIRCLE   = 1u << 2;
    constexpr uint8_t B0_TRIANGLE = 1u << 3;
    constexpr uint8_t B0_L1       = 1u << 4;
    constexpr uint8_t B0_R1       = 1u << 5;
    constexpr uint8_t B0_L2       = 1u << 6;
    // byte 1
    constexpr uint8_t B1_SELECT   = 1u << 0;
    constexpr uint8_t B1_START    = 1u << 1;
    constexpr uint8_t B1_PS       = 1u << 4;

    constexpr uint16_t MIN_GUITAR_LEN   = 7;
    constexpr uint16_t MIN_KEYBOARD_LEN = 16;
    // GH guitar tilt: accelX is ~0x200 at rest and drops when the neck points up
    constexpr uint16_t GH_TILT_THRESHOLD = 0x1A0;

    uint8_t hat_to_dpad(const Gamepad& gp, uint8_t hat)
    {
        switch (hat & 0x0F)
        {
            case 0: return gp.MAP_DPAD_UP;
            case 1: return gp.MAP_DPAD_UP_RIGHT;
            case 2: return gp.MAP_DPAD_RIGHT;
            case 3: return gp.MAP_DPAD_DOWN_RIGHT;
            case 4: return gp.MAP_DPAD_DOWN;
            case 5: return gp.MAP_DPAD_DOWN_LEFT;
            case 6: return gp.MAP_DPAD_LEFT;
            case 7: return gp.MAP_DPAD_UP_LEFT;
            default: return gp.MAP_DPAD_NONE; // 8 / 0x1F = neutral
        }
    }

    inline int16_t u8_to_i16(uint8_t v) { return static_cast<int16_t>((static_cast<int32_t>(v) << 8 | v) - 32768); }

    // Skips to the 1st byte of the data if the HID descriptor declares a Report ID item (0x85)
    uint8_t descriptor_uses_report_id(const uint8_t* desc, uint16_t len)
    {
        for (uint16_t i = 0; desc && i < len; )
        {
            uint8_t prefix = desc[i];
            if (prefix == 0xFE) { // long item
                if (i + 1 >= len) break;
                i += 3 + desc[i + 1];
                continue;
            }
            if ((prefix & 0xFC) == 0x84) return 1;
            static const uint8_t sizes[4] = {0, 1, 2, 4};
            i += 1 + sizes[prefix & 0x03];
        }
        return 0;
    }
}

void RockBandHost::initialize(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report_desc, uint16_t desc_len)
{
    gamepad.set_analog_host(false);
    report_offset_ = descriptor_uses_report_id(report_desc, desc_len);

    if (variant_ == Variant::KEYBOARD)
    {
        uint16_t vid = 0, pid = 0;
        tuh_vid_pid_get(address, &vid, &pid);
        if (vid == 0x12BA) // PS3 keyboard needs the enable feature report; the Wii one does not
        {
            static const uint8_t ENABLE[40] = {
                0xE9, 0x00, 0x89, 0x1B, 0x00, 0x00, 0x00, 0x02,
                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00,
                0x00, 0x00, 0x89, 0x00, 0x00, 0x00, 0x00, 0x00,
                0xE9, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
            };
            enable_buf_[0] = 0x00;
            std::memcpy(enable_buf_ + 1, ENABLE, sizeof(ENABLE));
            enable_request_.bmRequestType = 0x21;
            enable_request_.bRequest = 0x09; // SET_REPORT
            enable_request_.wValue = (HID_REPORT_TYPE_FEATURE << 8) | 0x00;
            enable_request_.wIndex = instance;
            enable_request_.wLength = sizeof(enable_buf_);

            tuh_xfer_s xfer = {};
            xfer.daddr = address;
            xfer.ep_addr = 0x00;
            xfer.setup = &enable_request_;
            xfer.buffer = enable_buf_;
            xfer.complete_cb = nullptr;
            xfer.user_data = 0;
            tuh_control_xfer(&xfer);
        }
    }

    tuh_hid_receive_report(address, instance);
}

void RockBandHost::process_report(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report, uint16_t len)
{
    if (len > report_offset_)
    {
        report += report_offset_;
        len -= report_offset_;

        const uint16_t n = std::min<uint16_t>(len, sizeof(prev_));
        if (n != prev_len_ || std::memcmp(prev_, report, n) != 0)
        {
            if (variant_ == Variant::KEYBOARD)
                process_keyboard(gamepad, report, len);
            else
                process_guitar(gamepad, report, len);

            std::memcpy(prev_, report, n);
            prev_len_ = static_cast<uint8_t>(n);
        }
    }
    tuh_hid_receive_report(address, instance);
}

bool RockBandHost::send_feedback(Gamepad& gamepad, uint8_t address, uint8_t instance)
{
    return true;
}

void RockBandHost::process_guitar(Gamepad& gamepad, const uint8_t* r, uint16_t len)
{
    if (len < MIN_GUITAR_LEN) return;

    Gamepad::PadIn gp_in;
    gp_in.dpad = hat_to_dpad(gamepad, r[2]);

    if (r[1] & B1_SELECT) gp_in.buttons |= gamepad.MAP_BUTTON_BACK;
    if (r[1] & B1_START)  gp_in.buttons |= gamepad.MAP_BUTTON_START;
    if (r[1] & B1_PS)     gp_in.buttons |= gamepad.MAP_BUTTON_SYS;

    bool tilt = false;
    uint8_t whammy = 0;

    if (variant_ == Variant::RB_GUITAR)
    {
        if (r[0] & B0_CROSS)    gp_in.buttons |= gamepad.MAP_BUTTON_A; // green
        if (r[0] & B0_CIRCLE)   gp_in.buttons |= gamepad.MAP_BUTTON_B; // red
        if (r[0] & B0_SQUARE)   gp_in.buttons |= gamepad.MAP_BUTTON_X; // blue
        if (r[0] & B0_TRIANGLE) gp_in.buttons |= gamepad.MAP_BUTTON_Y; // yellow
        if (r[0] & B0_L1)       gp_in.buttons |= gamepad.MAP_BUTTON_LB; // orange
        if (r[0] & B0_L2)       gp_in.buttons |= gamepad.MAP_BUTTON_L3; // solo flag
        tilt = (r[0] & B0_R1) != 0;
        // Whammy: 0x00 released .. 0xFF fully pressed, parks at 0x7F when idle
        whammy = (r[5] == 0x7F) ? 0 : r[5];
        gp_in.trigger_l = r[6]; // pickup switch
    }
    else // GH_GUITAR
    {
        if (r[0] & B0_CROSS)    gp_in.buttons |= gamepad.MAP_BUTTON_A; // green
        if (r[0] & B0_CIRCLE)   gp_in.buttons |= gamepad.MAP_BUTTON_B; // red
        if (r[0] & B0_TRIANGLE) gp_in.buttons |= gamepad.MAP_BUTTON_X; // blue
        if (r[0] & B0_SQUARE)   gp_in.buttons |= gamepad.MAP_BUTTON_Y; // yellow
        if (r[0] & B0_L1)       gp_in.buttons |= gamepad.MAP_BUTTON_LB; // orange
        if (r[0] & B0_R1)       gp_in.buttons |= gamepad.MAP_BUTTON_L3; // star power pedal
        // Whammy rests at ~0x80 and goes up to 0xFF
        whammy = (r[5] <= 0x80) ? 0 : static_cast<uint8_t>(std::min<int>(255, (r[5] - 0x80) * 2));
        if (len >= 21)
        {
            uint16_t accel_x = static_cast<uint16_t>(r[19] | (r[20] << 8));
            tilt = accel_x < GH_TILT_THRESHOLD;
        }
    }

    if (tilt)
    {
        gp_in.buttons |= gamepad.MAP_BUTTON_RB;
        gp_in.analog[0] = 0xFF;
    }
    gp_in.joystick_rx = u8_to_i16(whammy);

    gamepad.set_pad_in(gp_in);
}

void RockBandHost::process_keyboard(Gamepad& gamepad, const uint8_t* r, uint16_t len)
{
    if (len < MIN_KEYBOARD_LEN) return;

    Gamepad::PadIn gp_in;
    gp_in.dpad = hat_to_dpad(gamepad, r[2]);

    if (r[0] & B0_CROSS)    gp_in.buttons |= gamepad.MAP_BUTTON_A;
    if (r[0] & B0_CIRCLE)   gp_in.buttons |= gamepad.MAP_BUTTON_B;
    if (r[0] & B0_SQUARE)   gp_in.buttons |= gamepad.MAP_BUTTON_X;
    if (r[0] & B0_TRIANGLE) gp_in.buttons |= gamepad.MAP_BUTTON_Y;
    if (r[1] & B1_SELECT)   gp_in.buttons |= gamepad.MAP_BUTTON_BACK;
    if (r[1] & B1_START)    gp_in.buttons |= gamepad.MAP_BUTTON_START;
    if (r[1] & B1_PS)       gp_in.buttons |= gamepad.MAP_BUTTON_SYS;

    // Pack the key data the way the Xbox 360 keyboard report carries it
    gp_in.trigger_l = r[5];                                                     // keys 1-8
    gp_in.trigger_r = r[6];                                                     // keys 9-16
    gp_in.joystick_lx = static_cast<int16_t>(r[7]  | (r[8]  << 8));             // keys 17-24 | vel1 + key 25
    gp_in.joystick_ly = static_cast<int16_t>(r[9]  | (r[10] << 8));             // vel2 | vel3
    gp_in.joystick_rx = static_cast<int16_t>(r[11] | (r[12] << 8));             // vel4 | vel5
    gp_in.joystick_ry = static_cast<int16_t>(r[13] | (r[14] << 8));             // overdrive | pedal
    gp_in.analog[0] = r[15] & 0x7F;                                             // touch strip
    gp_in.analog[1] = (len > 20) ? (r[20] & 0x01) : 0;                          // pedal connected

    gamepad.set_pad_in(gp_in);
}
