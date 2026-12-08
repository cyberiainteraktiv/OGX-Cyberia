#ifndef _TUH_GUNCON2_H_
#define _TUH_GUNCON2_H_

#include <cstdint>

#include "tusb.h"
#include "host/usbh.h"
#include "host/usbh_pvt.h"

//TinyUSB host class driver for the Namco GunCon2. The gun uses a vendor specific
//interface (not HID), so tuh_hid never mounts it. One gun is supported.

//Third 16-bit word of the 6 byte mode command. 0x0100 matches what the Linux
//driver sends for standard 15kHz video (bytes 00 00 00 00 00 01). Note that
//PCSX2 names this bit "progressive"; if aiming misbehaves, try 0x0000.
#ifndef GUNCON2_MODE
#define GUNCON2_MODE 0x0100
#endif

namespace tuh_guncon2
{
    static constexpr uint16_t VID = 0x0B9A;
    static constexpr uint16_t PID = 0x016A;
    static constexpr uint16_t REPORT_LEN = 6;

    const usbh_class_driver_t* class_driver();

    bool receive_report(uint8_t dev_addr);

    // User implemented callbacks
    void mount_cb(uint8_t dev_addr);
    void unmount_cb(uint8_t dev_addr);
    void report_received_cb(uint8_t dev_addr, const uint8_t* report, uint16_t len);

} // namespace tuh_guncon2

#endif // _TUH_GUNCON2_H_
