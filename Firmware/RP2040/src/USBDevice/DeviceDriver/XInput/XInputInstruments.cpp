#include "USBDevice/DeviceDriver/XInput/XInputInstruments.h"

void XInputGuitarDevice::fill_report(const Gamepad::PadIn& gp_in)
{
    // Buttons: A=green B=red X=blue Y=yellow LB=orange, L3=solo, dpad up/down=strum, Start/Back
    XInputDevice::fill_report(gp_in);

    in_report_.buttons[1] &= ~XInput::Buttons1::RB; // tilt is an axis on the 360 guitar, not a button

    in_report_.trigger_l = gp_in.trigger_l;         // pickup switch
    in_report_.trigger_r = 0;
    in_report_.joystick_lx = 0;
    in_report_.joystick_ly = 0;
    in_report_.joystick_rx = gp_in.joystick_rx;     // whammy: -32768 (rest) .. 32767 (fully pressed)
    in_report_.joystick_ry = gp_in.analog[0] ? 32767 : 0; // tilt
}

void XInputKeyboardDevice::fill_report(const Gamepad::PadIn& gp_in)
{
    XInputDevice::fill_report(gp_in);

    // Key data is pre-packed by the host driver in the Xbox 360 keyboard layout; pass it through
    in_report_.buttons[0] &= ~(XInput::Buttons0::L3 | XInput::Buttons0::R3);
    in_report_.trigger_l = gp_in.trigger_l;   // keys 1-8
    in_report_.trigger_r = gp_in.trigger_r;   // keys 9-16
    in_report_.joystick_lx = gp_in.joystick_lx;
    in_report_.joystick_ly = gp_in.joystick_ly;
    in_report_.joystick_rx = gp_in.joystick_rx;
    in_report_.joystick_ry = gp_in.joystick_ry;

    in_report_.reserved[0] = gp_in.analog[0]; // touch strip (report byte 14)
    in_report_.reserved[5] = gp_in.analog[1]; // pedal connected (report byte 19)
}
