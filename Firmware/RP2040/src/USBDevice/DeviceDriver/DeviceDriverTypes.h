#ifndef _DEVICE_DRIVER_TYPES_H_
#define _DEVICE_DRIVER_TYPES_H_

#include <cstdint>

enum class DeviceDriverType : uint8_t
{
    NONE = 0,
    XBOXOG,
    XBOXOG_SB,
    XBOXOG_XR,
    XINPUT,
    PS3,
    DINPUT,
    PSCLASSIC,
    SWITCH,
    WIIU,  // reserved: Wii U / Wii drivers are not built in this tree; keeps the values below stable
    WII,
    XBOXOG_LG, // Original Xbox light gun (appended to keep stored values stable)
    XINPUT_GUITAR,   // Xbox 360 Rock Band guitar (appended to keep stored values stable)
    XINPUT_KEYBOARD, // Xbox 360 Rock Band 3 keyboard
    WEBAPP = 100,
    UART_BRIDGE
};

#endif // _DEVICE_DRIVER_TYPES_H_