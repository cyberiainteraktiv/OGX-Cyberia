#ifndef _GUNCON2_HOST_H_
#define _GUNCON2_HOST_H_

#include <cstdint>

#include "USBHost/HostDriver/HostDriver.h"

namespace GunCon2
{
    //Button bits are active low on the wire
    namespace Buttons
    {
        static constexpr uint16_t C         = (1 << 1);
        static constexpr uint16_t B         = (1 << 2);
        static constexpr uint16_t A         = (1 << 3);
        static constexpr uint16_t DPAD_UP   = (1 << 4);
        static constexpr uint16_t DPAD_RIGHT= (1 << 5);
        static constexpr uint16_t DPAD_DOWN = (1 << 6);
        static constexpr uint16_t DPAD_LEFT = (1 << 7);
        static constexpr uint16_t TRIGGER   = (1 << 13);
        static constexpr uint16_t SELECT    = (1 << 14);
        static constexpr uint16_t START     = (1 << 15);
    }

    #pragma pack(push, 1)
    struct InReport
    {
        uint16_t buttons;
        uint16_t x;
        uint16_t y;
    };
    static_assert(sizeof(InReport) == 6, "GunCon2::InReport is not the correct size");
    #pragma pack(pop)
}

class GunCon2Host : public HostDriver
{
public:
    GunCon2Host(uint8_t idx)
        : HostDriver(idx) {}

    void initialize(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report_desc, uint16_t desc_len) override;
    void process_report(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report, uint16_t len) override;
    bool send_feedback(Gamepad& gamepad, uint8_t address, uint8_t instance) override;
};

#endif // _GUNCON2_HOST_H_
