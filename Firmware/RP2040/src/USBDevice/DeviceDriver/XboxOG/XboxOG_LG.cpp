#include <cstring>

#include "USBDevice/DeviceDriver/XboxOG/tud_xid/tud_xid.h"
#include "USBDevice/DeviceDriver/XboxOG/XboxOG_LG.h"

void XboxOGLGDevice::initialize()
{
    tud_xid::initialize(tud_xid::Type::LIGHTGUN);
    class_driver_ = *tud_xid::class_driver();

    std::memset(&in_report_, 0, sizeof(in_report_));
    in_report_.report_len = sizeof(XboxOG::LG::InReport);
    std::memset(out_report_, 0, sizeof(out_report_));
}

void XboxOGLGDevice::update_aim_fields()
{
    int16_t x = 0;
    int16_t y = 0;

    //Off screen is reported as (0, 0) with the "light visible" flag clear
    if (on_screen_)
    {
        x = aim_x_;
        y = aim_y_;
        lightgun::apply_calibration(calibration_, x, y);
    }

    in_report_.flags = on_screen_ ? XboxOG::LG::FLAG_LIGHT_VISIBLE : 0;
    in_report_.aim_x = x;
    in_report_.aim_y = y;
}

void XboxOGLGDevice::process(const uint8_t idx, Gamepad& gamepad)
{
    if (gamepad.new_pad_in())
    {
        Gamepad::GunState gun_state;
        Gamepad::PadIn gp_in = gamepad.get_pad_in(gun_state);
        const bool is_gun = (gun_state != Gamepad::GunState::NOT_A_GUN);

        //PadIn D-pad bits already match the XID layout
        in_report_.buttons = gp_in.dpad & 0x0F;
        if (gp_in.buttons & Gamepad::BUTTON_START) in_report_.buttons |= XboxOG::GP::Buttons::START;
        if (gp_in.buttons & Gamepad::BUTTON_BACK)  in_report_.buttons |= XboxOG::GP::Buttons::BACK;

        bool trigger = (gp_in.buttons & Gamepad::BUTTON_A) != 0;
        //A normal gamepad can also fire with the right trigger (useful for testing)
        if (!is_gun && gp_in.trigger_r >= 0x40) trigger = true;

        in_report_.a     = trigger ? 0xFF : 0;
        in_report_.b     = (gp_in.buttons & Gamepad::BUTTON_B)  ? 0xFF : 0;
        in_report_.x     = (gp_in.buttons & Gamepad::BUTTON_X)  ? 0xFF : 0;
        in_report_.y     = (gp_in.buttons & Gamepad::BUTTON_Y)  ? 0xFF : 0;
        in_report_.white = (gp_in.buttons & Gamepad::BUTTON_LB) ? 0xFF : 0;
        in_report_.black = (gp_in.buttons & Gamepad::BUTTON_RB) ? 0xFF : 0;

        aim_x_ = gp_in.joystick_lx;
        aim_y_ = Range::invert(gp_in.joystick_ly);
        on_screen_ = (gun_state != Gamepad::GunState::OFFSCREEN);

        update_aim_fields();
        report_pending_ = true;
    }

    if (tud_xid::get_lightgun_calibration(calibration_))
    {
        update_aim_fields();
        report_pending_ = true;
    }

    if (report_pending_)
    {
        if (tud_suspended())
        {
            tud_remote_wakeup();
        }
        //Keep the report pending while the endpoint is busy, so a final
        //change (e.g. trigger release) is never dropped
        if (tud_xid::send_report_ready(0) &&
            tud_xid::send_report(0, reinterpret_cast<const uint8_t*>(&in_report_), sizeof(in_report_)))
        {
            report_pending_ = false;
        }
    }

    //The gun has no motors; just keep the OUT endpoint drained
    tud_xid::receive_report(0, out_report_, sizeof(out_report_));
}

uint16_t XboxOGLGDevice::get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen)
{
    std::memcpy(buffer, &in_report_, sizeof(in_report_));
    return sizeof(in_report_);
}

void XboxOGLGDevice::set_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t const *buffer, uint16_t bufsize) {}

bool XboxOGLGDevice::vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request)
{
    return tud_xid::class_driver()->control_xfer_cb(rhport, stage, request);
}

const uint16_t* XboxOGLGDevice::get_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    const char *value = reinterpret_cast<const char*>(XboxOG::GP::STRING_DESCRIPTORS[index]);
    return get_string_descriptor(value, index);
}

const uint8_t* XboxOGLGDevice::get_descriptor_device_cb()
{
    return reinterpret_cast<const uint8_t*>(&XboxOG::LG::DEVICE_DESCRIPTORS);
}

const uint8_t* XboxOGLGDevice::get_hid_descriptor_report_cb(uint8_t itf)
{
    return nullptr;
}

const uint8_t* XboxOGLGDevice::get_descriptor_configuration_cb(uint8_t index)
{
    return XboxOG::LG::CONFIGURATION_DESCRIPTORS;
}

const uint8_t* XboxOGLGDevice::get_descriptor_device_qualifier_cb()
{
    return nullptr;
}
