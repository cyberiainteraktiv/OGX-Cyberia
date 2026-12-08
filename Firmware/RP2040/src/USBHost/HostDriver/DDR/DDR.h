#ifndef _DDR_HOST_H_
#define _DDR_HOST_H_

#include <cstdint>
#include <cstring>
#include "USBHost/HostDriver/HostDriver.h"

namespace DDR 
{
    #pragma pack(push, 1)
    struct InReport {
        uint8_t x;
        uint8_t y;
        uint8_t padding;
        uint8_t z;
        uint8_t rz;
        uint8_t arrows;
        uint8_t buttons;
        uint8_t reserved;

        InReport() { std::memset(this, 0, sizeof(InReport)); }
    };
    #pragma pack(pop)

    static constexpr uint8_t ARROW_A = 0x40;
    static constexpr uint8_t ARROW_B = 0x20;
    static constexpr uint8_t ARROW_C = 0x10;
    static constexpr uint8_t ARROW_D = 0x80;

    static constexpr uint8_t BTN_1      = 0x04;
    static constexpr uint8_t BTN_2      = 0x08;
    static constexpr uint8_t BTN_3      = 0x02;
    static constexpr uint8_t BTN_4      = 0x01;
    static constexpr uint8_t BTN_5      = 0x10;
    static constexpr uint8_t BTN_SELECT = 0x20;
}

class DDRHost : public HostDriver
{
public:
    DDRHost(uint8_t idx) : HostDriver(idx) {}

    void initialize(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report_desc, uint16_t desc_len) override;
    void process_report(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report, uint16_t len) override;
    bool send_feedback(Gamepad& gamepad, uint8_t address, uint8_t instance) override;

private:
    DDR::InReport prev_in_report_{};
};

#endif // _DDR_HOST_H_
