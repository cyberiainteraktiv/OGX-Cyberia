#include <cstring>
#include "host/usbh.h"
#include "class/hid/hid_host.h"
#include "USBHost/HostDriver/DDR/DDR.h"

void DDRHost::initialize(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report_desc, uint16_t desc_len)
{
    std::memset(&prev_in_report_, 0xFF, sizeof(prev_in_report_));

    gamepad.set_analog_host(false);

    gamepad.set_pad_in(Gamepad::PadIn{});

    tuh_hid_receive_report(address, instance);
}

void DDRHost::process_report(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report, uint16_t len)
{
    if (instance != 0) return;

    tuh_hid_receive_report(address, instance);

    if (len < 7) return;

    const DDR::InReport* in = reinterpret_cast<const DDR::InReport*>(report);

    if (std::memcmp(&prev_in_report_, in, sizeof(DDR::InReport)) == 0) return;
    std::memcpy(&prev_in_report_, in, sizeof(DDR::InReport));

    Gamepad::PadIn gp_in;

    if (in->arrows & DDR::ARROW_A) gp_in.dpad |= gamepad.MAP_DPAD_UP;
    if (in->arrows & DDR::ARROW_B) gp_in.dpad |= gamepad.MAP_DPAD_DOWN;
    if (in->arrows & DDR::ARROW_C) gp_in.dpad |= gamepad.MAP_DPAD_LEFT;
    if (in->arrows & DDR::ARROW_D) gp_in.dpad |= gamepad.MAP_DPAD_RIGHT;

    if (in->buttons & DDR::BTN_1)      gp_in.buttons |= gamepad.MAP_BUTTON_A;
    if (in->buttons & DDR::BTN_2)      gp_in.buttons |= gamepad.MAP_BUTTON_B;
    if (in->buttons & DDR::BTN_3)      gp_in.buttons |= gamepad.MAP_BUTTON_X;
    if (in->buttons & DDR::BTN_4)      gp_in.buttons |= gamepad.MAP_BUTTON_Y;
    if (in->buttons & DDR::BTN_5)      gp_in.buttons |= gamepad.MAP_BUTTON_START;
    if (in->buttons & DDR::BTN_SELECT) gp_in.buttons |= gamepad.MAP_BUTTON_BACK;

    gamepad.set_pad_in(gp_in);
}

bool DDRHost::send_feedback(Gamepad& gamepad, uint8_t address, uint8_t instance) { return true; }
