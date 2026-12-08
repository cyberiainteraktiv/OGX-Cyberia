#include <cstring>

#include "LightGun/LightGunMath.h"
#include "USBHost/HostDriver/GunCon2/tuh_guncon2.h"
#include "USBHost/HostDriver/GunCon2/GunCon2.h"

void GunCon2Host::initialize(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report_desc, uint16_t desc_len)
{
    tuh_guncon2::receive_report(address);
}

void GunCon2Host::process_report(Gamepad& gamepad, uint8_t address, uint8_t instance, const uint8_t* report, uint16_t len)
{
    if (len < sizeof(GunCon2::InReport))
    {
        tuh_guncon2::receive_report(address);
        return;
    }

    GunCon2::InReport in_report;
    std::memcpy(&in_report, report, sizeof(in_report));
    const uint16_t buttons = static_cast<uint16_t>(~in_report.buttons);

    Gamepad::PadIn gp_in;

    if (buttons & GunCon2::Buttons::DPAD_UP)    gp_in.dpad |= gamepad.MAP_DPAD_UP;
    if (buttons & GunCon2::Buttons::DPAD_DOWN)  gp_in.dpad |= gamepad.MAP_DPAD_DOWN;
    if (buttons & GunCon2::Buttons::DPAD_LEFT)  gp_in.dpad |= gamepad.MAP_DPAD_LEFT;
    if (buttons & GunCon2::Buttons::DPAD_RIGHT) gp_in.dpad |= gamepad.MAP_DPAD_RIGHT;

    //Trigger -> Xbox A (the Xbox light gun trigger), side buttons shift along one
    if (buttons & GunCon2::Buttons::TRIGGER)    gp_in.buttons |= gamepad.MAP_BUTTON_A;
    if (buttons & GunCon2::Buttons::A)          gp_in.buttons |= gamepad.MAP_BUTTON_B;
    if (buttons & GunCon2::Buttons::B)          gp_in.buttons |= gamepad.MAP_BUTTON_X;
    if (buttons & GunCon2::Buttons::C)          gp_in.buttons |= gamepad.MAP_BUTTON_Y;
    if (buttons & GunCon2::Buttons::SELECT)     gp_in.buttons |= gamepad.MAP_BUTTON_BACK;
    if (buttons & GunCon2::Buttons::START)      gp_in.buttons |= gamepad.MAP_BUTTON_START;

    //Aim goes in the left stick (PadIn convention: positive Y is down). The
    //profile's stick deadzone/curve settings are deliberately not applied.
    Gamepad::GunState gun_state = Gamepad::GunState::OFFSCREEN;
    if (lightgun::guncon2_on_screen(in_report.x, in_report.y))
    {
        gun_state = Gamepad::GunState::ONSCREEN;
        gp_in.joystick_lx = lightgun::scale_axis(in_report.x, GUNCON2_RAW_X_MIN, GUNCON2_RAW_X_MAX);
        gp_in.joystick_ly = lightgun::scale_axis(in_report.y, GUNCON2_RAW_Y_MIN, GUNCON2_RAW_Y_MAX);
    }

    gamepad.set_gun_pad_in(gp_in, gun_state);

    tuh_guncon2::receive_report(address);
}

bool GunCon2Host::send_feedback(Gamepad& gamepad, uint8_t address, uint8_t instance)
{
    return true;
}
