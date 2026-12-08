#ifndef _XINPUT_DEVICE_H_
#define _XINPUT_DEVICE_H_

#include "USBDevice/DeviceDriver/DeviceDriver.h"
#include "Descriptors/XInput.h"

class XInputDevice : public DeviceDriver 
{
public:
    // subtype = XInput controller subtype byte in the config descriptor (0x01 = gamepad,
    // 0x06 = guitar, 0x0F = keyboard)
    explicit XInputDevice(uint8_t subtype = XInput::SUBTYPE_GAMEPAD);
    void initialize() override;
    void process(const uint8_t idx, Gamepad& gamepad)  override;
    uint16_t get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) override;
    void set_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t const *buffer, uint16_t bufsize) override;
    bool vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request) override;
    const uint16_t* get_descriptor_string_cb(uint8_t index, uint16_t langid) override;
    const uint8_t* get_descriptor_device_cb() override;
    const uint8_t* get_hid_descriptor_report_cb(uint8_t itf)  override;
    const uint8_t* get_descriptor_configuration_cb(uint8_t index) override;
    const uint8_t* get_descriptor_device_qualifier_cb() override;

protected:
    // Turns the gamepad state into in_report_ (the default is the normal gamepad mapping)
    virtual void fill_report(const Gamepad::PadIn& gp_in);

    XInput::InReport in_report_;

private:
    XInput::OutReport out_report_;
    uint8_t config_desc_[sizeof(XInput::DESC_CONFIGURATION)];
};

#endif // _XINPUT_DEVICE_H_
