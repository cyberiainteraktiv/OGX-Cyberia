#ifndef _XINPUT_INSTRUMENTS_DEVICE_H_
#define _XINPUT_INSTRUMENTS_DEVICE_H_

#include "USBDevice/DeviceDriver/XInput/XInput.h"

// Xbox 360 Rock Band guitar (XInput subtype 0x06).
// Input comes from RockBandHost's guitar convention (see RockBand.h).
class XInputGuitarDevice : public XInputDevice
{
public:
    XInputGuitarDevice() : XInputDevice(XInput::SUBTYPE_GUITAR) {}

protected:
    void fill_report(const Gamepad::PadIn& gp_in) override;
};

// Xbox 360 Rock Band 3 keyboard (XInput subtype 0x0F).
// Input comes from RockBandHost's keyboard convention (see RockBand.h).
class XInputKeyboardDevice : public XInputDevice
{
public:
    XInputKeyboardDevice() : XInputDevice(XInput::SUBTYPE_KEYBOARD) {}

protected:
    void fill_report(const Gamepad::PadIn& gp_in) override;
};

#endif // _XINPUT_INSTRUMENTS_DEVICE_H_
