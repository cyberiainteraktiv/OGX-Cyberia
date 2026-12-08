#ifndef _XBOXOG_LG_DEVICE_H_
#define _XBOXOG_LG_DEVICE_H_

#include <cstdint>

#include "USBDevice/DeviceDriver/DeviceDriver.h"
#include "Descriptors/XboxOG.h"
#include "LightGun/LightGunMath.h"

//Original Xbox light gun. Only D+/D-/5V/GND are used: the controller port's
//yellow video sync wire stays unconnected.
class XboxOGLGDevice : public DeviceDriver
{
public:
    void initialize() override;
    void process(const uint8_t idx, Gamepad& gamepad) override;
    uint16_t get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) override;
    void set_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t const *buffer, uint16_t bufsize) override;
    bool vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request) override;
    const uint16_t* get_descriptor_string_cb(uint8_t index, uint16_t langid) override;
    const uint8_t* get_descriptor_device_cb() override;
    const uint8_t* get_hid_descriptor_report_cb(uint8_t itf)  override;
    const uint8_t* get_descriptor_configuration_cb(uint8_t index) override;
    const uint8_t* get_descriptor_device_qualifier_cb() override;

private:
    XboxOG::LG::InReport in_report_;
    uint8_t out_report_[sizeof(XboxOG::GP::OutReport)];

    //Aim before calibration, Xbox convention (positive Y is up)
    int16_t aim_x_{0};
    int16_t aim_y_{0};
    bool on_screen_{false};
    bool report_pending_{false};

    lightgun::Calibration calibration_;

    void update_aim_fields();
};

#endif // _XBOXOG_LG_DEVICE_H_
