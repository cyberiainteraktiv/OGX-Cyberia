#include <atomic>
#include <cstring>
#include <functional>
#include <pico/mutex.h>
#if !defined(CONFIG_OGXM_BT_DONGLE)
#include <pico/cyw43_arch.h>
#endif

#include "btstack_run_loop.h"
#if defined(CONFIG_OGXM_BT_DONGLE)
#include "gap.h"
#include "hci.h"
#include "hci_cmd.h"
// Not including tuh_btd.h: its C++ part pulls in TinyUSB, which clashes with BTstack's HID types
extern "C" void tuh_btd_rx_restart(void);
#include "ble/le_device_db.h"
#include "Bluetooth/bootsel_button.h"
#endif
#include "uni.h"
#include "parser/uni_hid_parser_ds5.h"

#include "sdkconfig.h"
#include "Bluepad32/Bluepad32.h"
#include "Board/board_api.h"
#include "Board/ogxm_log.h"
#if defined(CONFIG_OGXM_BT_DONGLE)
#include "OGXMini/OGXMini.h"
#endif

#ifndef CONFIG_BLUEPAD32_PLATFORM_CUSTOM
    #error "Pico W must use BLUEPAD32_PLATFORM_CUSTOM"
#endif

static_assert((CONFIG_BLUEPAD32_MAX_DEVICES == MAX_GAMEPADS), "Mismatch between BP32 and Gamepad max devices");

namespace bluepad32 {

static constexpr uint32_t FEEDBACK_TIME_MS = 250;      // refresh interval for most pads
static constexpr uint32_t FEEDBACK_TICK_MS = 50;        // timer resolution
static constexpr uint32_t SWITCH_FEEDBACK_TIME_MS = 100;    // Switch pads need frequent rumble refreshes
static uint32_t last_feedback_ms_[MAX_GAMEPADS]{};
static uint32_t last_keepalive_ms_[MAX_GAMEPADS]{};
static constexpr uint32_t SWITCH_KEEPALIVE_MS = 1000;   // idle heartbeat so Switch pads don't time out
static constexpr uint32_t LED_CHECK_TIME_MS = 500;

struct BTDevice {
    bool connected{false};
    Gamepad* gamepad{nullptr};
};

BTDevice bt_devices_[MAX_GAMEPADS];
btstack_timer_source_t feedback_timer_;
btstack_timer_source_t led_timer_;
bool led_timer_set_{false};
bool feedback_timer_set_{false};

// PS5: touchpad click toggles adaptive triggers (per-controller state)
static bool adaptive_trigger_enabled_[MAX_GAMEPADS]{false};
static bool prev_touchpad_clicked_[MAX_GAMEPADS]{false};

bool any_connected()
{
    for (auto& device : bt_devices_)
    {
        if (device.connected)
        {
            return true;
        }
    }
    return false;
}

bool is_wii_controller_connected(uint8_t idx)
{
    if (idx >= MAX_GAMEPADS) {
        return false;
    }
    uni_hid_device_t* bp_device = uni_hid_device_get_instance_for_idx(idx);
    return (bp_device != nullptr && bp_device->controller_type == CONTROLLER_TYPE_WiiController);
}

//This solves a function pointer/crash issue with bluepad32
void set_rumble(uni_hid_device_t* bp_device, uint16_t length, uint8_t rumble_l, uint8_t rumble_r)
{
    switch (bp_device->controller_type)
    {
        case CONTROLLER_TYPE_XBoxOneController:
            uni_hid_parser_xboxone_play_dual_rumble(bp_device, 0, length + 10, rumble_l, rumble_r);
            break;
        case CONTROLLER_TYPE_AndroidController:
            if (bp_device->vendor_id == UNI_HID_PARSER_STADIA_VID && bp_device->product_id == UNI_HID_PARSER_STADIA_PID) 
            {
                uni_hid_parser_stadia_play_dual_rumble(bp_device, 0, length, rumble_l, rumble_r);
            }
            break;
        case CONTROLLER_TYPE_PSMoveController:
            uni_hid_parser_psmove_play_dual_rumble(bp_device, 0, length, rumble_l, rumble_r);
            break;
        case CONTROLLER_TYPE_PS3Controller:
            uni_hid_parser_ds3_play_dual_rumble(bp_device, 0, length, rumble_l, rumble_r);
            break;
        case CONTROLLER_TYPE_PS4Controller:
            uni_hid_parser_ds4_play_dual_rumble(bp_device, 0, length, rumble_l, rumble_r);
            break;
        case CONTROLLER_TYPE_PS5Controller:
            uni_hid_parser_ds5_play_dual_rumble(bp_device, 0, length, rumble_l, rumble_r);
            break;
        case CONTROLLER_TYPE_WiiController:
            uni_hid_parser_wii_play_dual_rumble(bp_device, 0, length, rumble_l, rumble_r);
            break;
        case CONTROLLER_TYPE_SwitchProController:
        case CONTROLLER_TYPE_SwitchJoyConRight:
        case CONTROLLER_TYPE_SwitchJoyConLeft:
            uni_hid_parser_switch_play_dual_rumble(bp_device, 0, length, rumble_l, rumble_r);
            break;
        default:
            break;
    }
}

static void send_feedback_cb(btstack_timer_source *ts)
{
    uni_hid_device_t* bp_device = nullptr;

    for (uint8_t i = 0; i < MAX_GAMEPADS; ++i)
    {
        if (!bt_devices_[i].connected || 
            !(bp_device = uni_hid_device_get_instance_for_idx(i)))
        {
            continue;
        }

        const bool is_switch = (bp_device->controller_type == CONTROLLER_TYPE_SwitchProController ||
                                bp_device->controller_type == CONTROLLER_TYPE_SwitchJoyConRight ||
                                bp_device->controller_type == CONTROLLER_TYPE_SwitchJoyConLeft);
        const uint32_t interval = is_switch ? SWITCH_FEEDBACK_TIME_MS : FEEDBACK_TIME_MS;
        const uint32_t now = board_api::ms_since_boot();
        if (is_switch && now - last_keepalive_ms_[i] >= SWITCH_KEEPALIVE_MS &&
            now - last_feedback_ms_[i] >= SWITCH_KEEPALIVE_MS)
        {
            last_keepalive_ms_[i] = now;
            uni_hid_parser_switch_keepalive(bp_device);
        }
        if (now - last_feedback_ms_[i] < interval)
        {
            continue;
        }

        Gamepad::PadOut gp_out = bt_devices_[i].gamepad->get_pad_out();
        if (gp_out.rumble_l > 0 || gp_out.rumble_r > 0)
        {
            last_feedback_ms_[i] = now;
            // Duration must outlast the refresh interval, or the motors stop between refreshes
            const uint16_t duration = static_cast<uint16_t>(interval + (is_switch ? 100 : 0));
            set_rumble(bp_device, duration, gp_out.rumble_l, gp_out.rumble_r);
        }
    }

    btstack_run_loop_set_timer(ts, FEEDBACK_TICK_MS);
    btstack_run_loop_add_timer(ts);
}

#if defined(CONFIG_OGXM_BT_DONGLE)

// ---- USB dongle: BOOTSEL pairing button, status LED, scan control ----
//
// A USB dongle has one radio. Periodic BR/EDR inquiry and LE scanning keep it busy
// for a large part of the time, which delays HID reports of connected pads a lot,
// so scanning only runs while it is needed:
//  * pairing mode (BOOTSEL pressed): any controller may connect, for PAIRING_TIMEOUT_MS
//  * no pad connected: only already paired (bonded) controllers are accepted
// Paired pads that page the dongle themselves reconnect without any scanning.

static constexpr uint32_t STATUS_TICK_MS = 40;
static constexpr uint32_t PAIRING_TIMEOUT_MS = 60000;
static constexpr uint32_t PULSE_PERIOD_MS = 1200;

static bool pairing_active_ = false;
static uint32_t pairing_start_ms_ = 0;
static bool bootsel_prev_ = false;

// ---- Link watchdog ----
// While a pad is connected, poll the dongle with a harmless HCI command every
// WATCHDOG_POLL_MS. Its answer (or any other event) must show up quickly. If nothing
// arrives from the dongle for a long time, the USB event pipe is stuck and a pad that
// has gone away is never reported as disconnected. Recovery:
//  1. re-queue the USB IN transfers
//  2. if still silent, power cycle the HCI layer, which drops every connection
static constexpr uint32_t WATCHDOG_POLL_MS = 2000;
static constexpr uint32_t WATCHDOG_REQUEUE_MS = 8000;
static constexpr uint32_t WATCHDOG_RESET_MS = 14000;

static btstack_packet_callback_registration_t hci_event_reg_;
static uint32_t last_hci_event_ms_ = 0;
static uint32_t last_wd_poll_ms_ = 0;
static bool wd_requeued_ = false;
static bool wd_registered_ = false;

static void hci_event_cb(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size)
{
    (void)channel; (void)packet; (void)size;
    if (packet_type == HCI_EVENT_PACKET)
    {
        last_hci_event_ms_ = board_api::ms_since_boot();
        wd_requeued_ = false;
    }
}

static void watchdog_tick()
{
    const uint32_t now = board_api::ms_since_boot();
    if (!wd_registered_)
    {
        wd_registered_ = true;
        hci_event_reg_.callback = &hci_event_cb;
        hci_add_event_handler(&hci_event_reg_);
        last_hci_event_ms_ = now;
    }

    if (!any_connected())
    {
        last_hci_event_ms_ = now;
        last_wd_poll_ms_ = now;
        wd_requeued_ = false;
        return;
    }

    if (now - last_wd_poll_ms_ >= WATCHDOG_POLL_MS)
    {
        last_wd_poll_ms_ = now;
        if (hci_can_send_command_packet_now())
        {
            hci_send_cmd(&hci_read_local_version_information);
        }
    }

    const uint32_t silent = now - last_hci_event_ms_;
    if (silent > WATCHDOG_RESET_MS)
    {
        OGXM_LOG("BT watchdog: dongle silent, resetting HCI\n");
        last_hci_event_ms_ = now;
        wd_requeued_ = false;
        hci_power_control(HCI_POWER_OFF);
        hci_power_control(HCI_POWER_ON);
    }
    else if (silent > WATCHDOG_REQUEUE_MS && !wd_requeued_)
    {
        OGXM_LOG("BT watchdog: dongle silent, re-queueing USB transfers\n");
        wd_requeued_ = true;
        tuh_btd_rx_restart();
    }
}

static bool all_slots_connected()
{
    for (auto& device : bt_devices_)
    {
        if (!device.connected)
        {
            return false;
        }
    }
    return true;
}

// Called from BTstack context, so the "unsafe" variant is the right one
static void update_scanning()
{
#if defined(OGXM_BT_SCAN_ALWAYS)
    // Diagnostic build option: keep Bluepad32's original behavior (scan all the time)
    return;
#endif
    const bool free_slot = !all_slots_connected();
    const bool want_scan = free_slot && (pairing_active_ || !any_connected());
    uni_bt_enable_new_connections_unsafe(want_scan);
}

static void set_pairing(bool active)
{
    if (pairing_active_ == active)
    {
        return;
    }
    pairing_active_ = active;
    pairing_start_ms_ = board_api::ms_since_boot();
    OGXM_LOG(active ? "BT pairing mode on\n" : "BT pairing mode off\n");
    update_scanning();
}

static bool is_bonded(const bd_addr_t addr)
{
    link_key_t key;
    link_key_type_t type;
    if (gap_get_link_key_for_bd_addr(const_cast<uint8_t*>(addr), key, &type))
    {
        return true;
    }

    const int count = le_device_db_max_count();
    for (int i = 0; i < count; ++i)
    {
        int addr_type = BD_ADDR_TYPE_UNKNOWN;
        bd_addr_t db_addr;
        sm_key_t irk;
        le_device_db_info(i, &addr_type, db_addr, irk);
        if (addr_type != BD_ADDR_TYPE_UNKNOWN && bd_addr_cmp(db_addr, addr) == 0)
        {
            return true;
        }
    }
    return false;
}

static void show_status()
{
    if (any_connected())
    {
        board_api::set_led_rgb(0, 0, 0xFF);                 // steady blue: connected
    }
    else if (pairing_active_)
    {
        // pulsing blue: pairing (triangle wave)
        const uint32_t phase = (board_api::ms_since_boot() - pairing_start_ms_) % PULSE_PERIOD_MS;
        const uint32_t half = PULSE_PERIOD_MS / 2;
        const uint32_t level = (phase < half ? phase : PULSE_PERIOD_MS - phase) * 255 / half;
        board_api::set_led_rgb(0, 0, static_cast<uint8_t>(level));
    }
    else
    {
        board_api::set_led_rgb(0xFF, 0, 0);                 // red: dongle ready, no pad
    }
}

static void check_led_cb(btstack_timer_source *ts)
{
    // BOOTSEL: a press starts pairing mode, another press cancels it
    const bool bootsel = bootsel_button_pressed();
    if (bootsel && !bootsel_prev_)
    {
        set_pairing(!pairing_active_);
    }
    bootsel_prev_ = bootsel;

    if (pairing_active_ && (board_api::ms_since_boot() - pairing_start_ms_) > PAIRING_TIMEOUT_MS)
    {
        set_pairing(false);
    }

    watchdog_tick();
    show_status();

    btstack_run_loop_set_timer(ts, STATUS_TICK_MS);
    btstack_run_loop_add_timer(ts);
}

#else

static void check_led_cb(btstack_timer_source *ts)
{
    static bool led_state = false;

    led_state = !led_state;

    board_api::set_led(any_connected() ? true : led_state);

    btstack_run_loop_set_timer(ts, LED_CHECK_TIME_MS);
    btstack_run_loop_add_timer(ts);
}

#endif

//BT Driver

static void init(int argc, const char** arg_V) {
}

static void init_complete_cb(void) {
#if defined(CONFIG_OGXM_BT_DONGLE)
    update_scanning();      // reconnect scan for paired controllers only
#else
    uni_bt_enable_new_connections_unsafe(true);
#endif
    // uni_bt_del_keys_unsafe();
    uni_property_dump_all();
}

static uni_error_t device_discovered_cb(bd_addr_t addr, const char* name, uint16_t cod, uint8_t rssi) {
    if (!((cod & UNI_BT_COD_MINOR_MASK) & UNI_BT_COD_MINOR_GAMEPAD)) {
        return UNI_ERROR_IGNORE_DEVICE;
    }
#if defined(CONFIG_OGXM_BT_DONGLE)
    // Outside pairing mode only reconnect to controllers that were paired before
    if (!pairing_active_ && !is_bonded(addr)) {
        return UNI_ERROR_IGNORE_DEVICE;
    }
#endif
    return UNI_ERROR_SUCCESS;
}

static void device_connected_cb(uni_hid_device_t* device) {
#if defined(CONFIG_OGXM_BT_DONGLE)
    // A controller that starts the connection itself must not pair outside pairing mode
    if (!pairing_active_ && !is_bonded(device->conn.btaddr)) {
        OGXM_LOG("BT: rejecting unpaired controller, press BOOTSEL to pair\n");
        uni_hid_device_disconnect(device);
    }
#endif
}

static void device_disconnected_cb(uni_hid_device_t* device) {
    int idx = uni_hid_device_get_idx_for_instance(device);
    if (idx >= MAX_GAMEPADS || idx < 0) {
        return;
    }

    bt_devices_[idx].connected = false;
#if defined(CONFIG_OGXM_BT_DONGLE)
    update_scanning();
#endif
    prev_touchpad_clicked_[idx] = false;
    bt_devices_[idx].gamepad->reset_pad_in();

#if !defined(CONFIG_OGXM_BT_DONGLE)
    if (!led_timer_set_ && !any_connected()) {
        led_timer_set_ = true;
        led_timer_.process = check_led_cb;
        led_timer_.context = nullptr;
        btstack_run_loop_set_timer(&led_timer_, LED_CHECK_TIME_MS);
        btstack_run_loop_add_timer(&led_timer_);
    }
#endif
    if (feedback_timer_set_ && !any_connected()) {
        feedback_timer_set_ = false;
        btstack_run_loop_remove_timer(&feedback_timer_);
    }
}

static uni_error_t device_ready_cb(uni_hid_device_t* device) {    
    int idx = uni_hid_device_get_idx_for_instance(device);
    if (idx >= MAX_GAMEPADS || idx < 0) {
        return UNI_ERROR_SUCCESS;
    }

    bt_devices_[idx].connected = true;

#if defined(CONFIG_OGXM_BT_DONGLE)
    //Rumble and LEDs are picked by controller_type, so log what Bluepad32 detected
    OGXM_LOG("BT pad connected: slot " + OGXM_TO_STRING(idx) +
             ", type " + OGXM_TO_STRING(static_cast<int>(device->controller_type)) +
             ", vid " + OGXM_TO_STRING(device->vendor_id) +
             ", pid " + OGXM_TO_STRING(device->product_id) + "\n");

    // Standard boards keep the USB device hidden until a controller shows up
    OGXMini::host_mounted(true);
    set_pairing(false);     // paired, leave pairing mode
    update_scanning();
#endif

    // PS5: start with adaptive triggers off; touchpad click toggles them.
    if (device->controller_type == CONTROLLER_TYPE_PS5Controller) {
        adaptive_trigger_enabled_[idx] = false;
        ds5_adaptive_trigger_effect_t off = ds5_new_adaptive_trigger_effect_off();
        ds5_set_adaptive_trigger_effect(device, UNI_ADAPTIVE_TRIGGER_TYPE_LEFT, &off);
        ds5_set_adaptive_trigger_effect(device, UNI_ADAPTIVE_TRIGGER_TYPE_RIGHT, &off);
    }

#if !defined(CONFIG_OGXM_BT_DONGLE)
    if (led_timer_set_) {
        led_timer_set_ = false;
        btstack_run_loop_remove_timer(&led_timer_);
        board_api::set_led(true);
    }
#endif
    if (!feedback_timer_set_) {
        feedback_timer_set_ = true;
        feedback_timer_.process = send_feedback_cb;
        feedback_timer_.context = nullptr;
        btstack_run_loop_set_timer(&feedback_timer_, FEEDBACK_TICK_MS);
        btstack_run_loop_add_timer(&feedback_timer_);
    }
    return UNI_ERROR_SUCCESS;
}

static void oob_event_cb(uni_platform_oob_event_t event, void* data) {
	return;
}

static void controller_data_cb(uni_hid_device_t* device, uni_controller_t* controller) {
    static uni_gamepad_t prev_uni_gp[MAX_GAMEPADS] = {};

    if (controller->klass != UNI_CONTROLLER_CLASS_GAMEPAD){
        return;
    }

    uni_gamepad_t *uni_gp = &controller->gamepad;
    int idx = uni_hid_device_get_idx_for_instance(device);
    if (idx < 0 || idx >= static_cast<int>(MAX_GAMEPADS)) {
        return;
    }

    // PS5: capture/mute button toggles adaptive triggers (touchpad click is not in Bluepad32 misc_buttons)
    if (device->controller_type == CONTROLLER_TYPE_PS5Controller) {
        bool touchpad_clicked = (uni_gp->misc_buttons & MISC_BUTTON_CAPTURE) != 0;
        if (touchpad_clicked && !prev_touchpad_clicked_[idx]) {
            adaptive_trigger_enabled_[idx] = !adaptive_trigger_enabled_[idx];
            if (adaptive_trigger_enabled_[idx]) {
                ds5_adaptive_trigger_effect_t on = ds5_new_adaptive_trigger_effect_feedback(5, 4);
                ds5_set_adaptive_trigger_effect(device, UNI_ADAPTIVE_TRIGGER_TYPE_LEFT, &on);
                ds5_set_adaptive_trigger_effect(device, UNI_ADAPTIVE_TRIGGER_TYPE_RIGHT, &on);
            } else {
                ds5_adaptive_trigger_effect_t off = ds5_new_adaptive_trigger_effect_off();
                ds5_set_adaptive_trigger_effect(device, UNI_ADAPTIVE_TRIGGER_TYPE_LEFT, &off);
                ds5_set_adaptive_trigger_effect(device, UNI_ADAPTIVE_TRIGGER_TYPE_RIGHT, &off);
            }
        }
        prev_touchpad_clicked_[idx] = touchpad_clicked;
    }

    Gamepad* gamepad = bt_devices_[idx].gamepad;
    Gamepad::PadIn gp_in;

    switch (uni_gp->dpad) 
    {
        case DPAD_UP:
            gp_in.dpad = gamepad->MAP_DPAD_UP;
            break;
        case DPAD_DOWN:
            gp_in.dpad = gamepad->MAP_DPAD_DOWN;
            break;
        case DPAD_LEFT:
            gp_in.dpad = gamepad->MAP_DPAD_LEFT;
            break;
        case DPAD_RIGHT:
            gp_in.dpad = gamepad->MAP_DPAD_RIGHT;
            break;
        case DPAD_UP | DPAD_RIGHT:
            gp_in.dpad = gamepad->MAP_DPAD_UP_RIGHT;
            break;
        case DPAD_DOWN | DPAD_RIGHT:
            gp_in.dpad = gamepad->MAP_DPAD_DOWN_RIGHT;
            break;
        case DPAD_DOWN | DPAD_LEFT:
            gp_in.dpad = gamepad->MAP_DPAD_DOWN_LEFT;
            break;
        case DPAD_UP | DPAD_LEFT:
            gp_in.dpad = gamepad->MAP_DPAD_UP_LEFT;
            break;
        default:
            break;
    }

    if (uni_gp->buttons & BUTTON_A) gp_in.buttons |= gamepad->MAP_BUTTON_A;
    if (uni_gp->buttons & BUTTON_B) gp_in.buttons |= gamepad->MAP_BUTTON_B;
    if (uni_gp->buttons & BUTTON_X) gp_in.buttons |= gamepad->MAP_BUTTON_X;
    if (uni_gp->buttons & BUTTON_Y) gp_in.buttons |= gamepad->MAP_BUTTON_Y;
    if (uni_gp->buttons & BUTTON_SHOULDER_L) gp_in.buttons |= gamepad->MAP_BUTTON_LB;
    if (uni_gp->buttons & BUTTON_SHOULDER_R) gp_in.buttons |= gamepad->MAP_BUTTON_RB;
    // Wii controllers report stick-click bits that are not real L3/R3 presses
    if (!is_wii_controller_connected(idx)) {
        if (uni_gp->buttons & BUTTON_THUMB_L)    gp_in.buttons |= gamepad->MAP_BUTTON_L3;
        if (uni_gp->buttons & BUTTON_THUMB_R)    gp_in.buttons |= gamepad->MAP_BUTTON_R3;
    }
    if (uni_gp->misc_buttons & MISC_BUTTON_BACK)    gp_in.buttons |= gamepad->MAP_BUTTON_BACK;
    if (uni_gp->misc_buttons & MISC_BUTTON_START)   gp_in.buttons |= gamepad->MAP_BUTTON_START;
    if (uni_gp->misc_buttons & MISC_BUTTON_SYSTEM)  gp_in.buttons |= gamepad->MAP_BUTTON_SYS;

    // Prefer analog triggers (brake / throttle) when present, but fall back to the digital trigger
    // buttons (e.g. Wii U LT / RT) when the analog value is zero.
    // Wii controllers: the Z button (shoulder) also reports brake/throttle, but should only map to
    // LB/RB, so skip trigger mapping while a shoulder button is pressed on those.
    const bool wii_shoulder_pressed = is_wii_controller_connected(idx) &&
                                      ((uni_gp->buttons & BUTTON_SHOULDER_L) || (uni_gp->buttons & BUTTON_SHOULDER_R));
    if (!wii_shoulder_pressed) {
        gp_in.trigger_l = gamepad->scale_trigger_l<10>(static_cast<uint16_t>(uni_gp->brake));
        gp_in.trigger_r = gamepad->scale_trigger_r<10>(static_cast<uint16_t>(uni_gp->throttle));

        if (gp_in.trigger_l == 0 && (uni_gp->buttons & BUTTON_TRIGGER_L)) {
            gp_in.trigger_l = 0xFF;
        }
        if (gp_in.trigger_r == 0 && (uni_gp->buttons & BUTTON_TRIGGER_R)) {
            gp_in.trigger_r = 0xFF;
        }
    }
    
    std::tie(gp_in.joystick_lx, gp_in.joystick_ly) = gamepad->scale_joystick_l<10>(uni_gp->axis_x, uni_gp->axis_y);
    std::tie(gp_in.joystick_rx, gp_in.joystick_ry) = gamepad->scale_joystick_r<10>(uni_gp->axis_rx, uni_gp->axis_ry);

    gamepad->set_pad_in(gp_in);
}

const uni_property_t* get_property_cb(uni_property_idx_t idx) 
{
    return nullptr;
}

uni_platform* get_driver() 
{
    static uni_platform driver = 
    {
        .name = "OGXMiniW",
        .init = init,
        .on_init_complete = init_complete_cb,
        .on_device_discovered = device_discovered_cb,
        .on_device_connected = device_connected_cb,
        .on_device_disconnected = device_disconnected_cb,
        .on_device_ready = device_ready_cb,
        .on_controller_data = controller_data_cb,
        .get_property = get_property_cb,
        .on_oob_event = oob_event_cb,
    };
    return &driver;
}

//Public API

void init(Gamepad(&gamepads)[MAX_GAMEPADS])
{
    for (uint8_t i = 0; i < MAX_GAMEPADS; ++i)
    {
        bt_devices_[i].gamepad = &gamepads[i];
    }

    uni_platform_set_custom(get_driver());
    uni_init(0, nullptr);

#if defined(CONFIG_OGXM_BT_DONGLE) && !defined(OGXM_BT_ALLOW_SNIFF)
    // Sniff mode lets pads sleep between packets, which adds latency. Role switch only.
    gap_set_default_link_policy_settings(LM_LINK_POLICY_ENABLE_ROLE_SWITCH);
#endif

    led_timer_set_ = true;
    led_timer_.process = check_led_cb;
    led_timer_.context = nullptr;
    btstack_run_loop_set_timer(&led_timer_, LED_CHECK_TIME_MS);
    btstack_run_loop_add_timer(&led_timer_);
}

void run_task(Gamepad(&gamepads)[MAX_GAMEPADS])
{
    init(gamepads);
    btstack_run_loop_execute();
}

} // namespace bluepad32
