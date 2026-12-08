#include <stddef.h>
#include <stdint.h>

#include "btstack_config.h"
#include "hci.h"
#include "hci_transport.h"
#include "hci_transport_tuh_btd.h"
#include "USBHost/HostDriver/BluetoothDongle/tuh_btd.h"

// Everything runs on core1 inside tuh_task()/btstack_dongle_poll(), so no locking.

static void (*packet_handler)(uint8_t packet_type, uint8_t* packet, uint16_t size);
static bool is_open;

static void emit_packet_sent(void) {
    static const uint8_t event[] = { HCI_EVENT_TRANSPORT_PACKET_SENT, 0 };
    if (is_open && packet_handler) {
        packet_handler(HCI_EVENT_PACKET, (uint8_t*)event, sizeof(event));
    }
}

static void on_event(uint8_t* event, uint16_t len) {
    if (is_open && packet_handler) {
        packet_handler(HCI_EVENT_PACKET, event, len);
    }
}

static void on_acl(uint8_t* acl, uint16_t len) {
    if (is_open && packet_handler) {
        packet_handler(HCI_ACL_DATA_PACKET, acl, len);
    }
}

static void transport_init(const void* transport_config) {
    (void)transport_config;
}

static int transport_open(void) {
    if (!tuh_btd_mounted()) {
        return -1;
    }
    static const tuh_btd_callbacks_t callbacks = {
        .on_event    = on_event,
        .on_acl      = on_acl,
        .on_cmd_sent = emit_packet_sent,
        .on_acl_sent = emit_packet_sent,
    };
    tuh_btd_set_callbacks(&callbacks);
    is_open = true;
    tuh_btd_rx_enable(true);
    return 0;
}

static int transport_close(void) {
    is_open = false;
    tuh_btd_rx_enable(false);
    return 0;
}

static void transport_register_packet_handler(void (*handler)(uint8_t packet_type, uint8_t* packet, uint16_t size)) {
    packet_handler = handler;
}

static int transport_can_send_packet_now(uint8_t packet_type) {
    switch (packet_type) {
        case HCI_COMMAND_DATA_PACKET: return tuh_btd_can_send_cmd();
        case HCI_ACL_DATA_PACKET:     return tuh_btd_can_send_acl();
        default:                      return 0;
    }
}

static int transport_send_packet(uint8_t packet_type, uint8_t* packet, int size) {
    bool ok = false;
    switch (packet_type) {
        case HCI_COMMAND_DATA_PACKET: ok = tuh_btd_send_cmd(packet, (uint16_t)size); break;
        case HCI_ACL_DATA_PACKET:     ok = tuh_btd_send_acl(packet, (uint16_t)size); break;
        default: break;
    }
    return ok ? 0 : -1;
}

static const hci_transport_t transport = {
    "TinyUSB-BTD",
    &transport_init,
    &transport_open,
    &transport_close,
    &transport_register_packet_handler,
    &transport_can_send_packet_now,
    &transport_send_packet,
    NULL, // set_baudrate
    NULL, // reset_link
    NULL, // set_sco_config
};

const hci_transport_t* hci_transport_tuh_btd_instance(void) {
    return &transport;
}
