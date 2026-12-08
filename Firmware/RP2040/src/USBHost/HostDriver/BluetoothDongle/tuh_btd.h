#ifndef _TUH_BTD_H_
#define _TUH_BTD_H_

/* TinyUSB host class driver for a generic USB Bluetooth dongle (HCI over USB,
 * "H2" transport: class 0xE0, subclass 0x01, protocol 0x01), e.g. CSR8510.
 *
 * The public API is plain C and only needs stdint/stdbool, so that the BTstack
 * HCI transport (C, hci_transport_tuh_btd.c) can use it without pulling in
 * tinyusb headers. All callbacks run in the context of tuh_task().
 *
 * Only one dongle is supported. SCO/ISO (interface 1) is ignored. */

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TUH_BTD_EVT_MAX     (2 + 255)       // HCI event header + max parameters
#define TUH_BTD_ACL_MAX     (1700)          // HCI ACL header(4) + payload
#define TUH_BTD_CMD_MAX     (3 + 255)       // HCI command header + max parameters
#define TUH_BTD_PRE_BUFFER  (6)             // spare bytes in front of incoming packets (BTstack HCI_INCOMING_PRE_BUFFER_SIZE)

typedef struct {
    // Complete HCI event. 'event' points to TUH_BTD_PRE_BUFFER writable bytes before it.
    void (*on_event)(uint8_t* event, uint16_t len);
    // Complete HCI ACL packet (4 byte header included), same buffer rules as above.
    void (*on_acl)(uint8_t* acl, uint16_t len);
    // A command/ACL packet passed to tuh_btd_send_*() was fully sent (or failed).
    void (*on_cmd_sent)(void);
    void (*on_acl_sent)(void);
} tuh_btd_callbacks_t;

// HCI data callbacks, set by the BTstack transport.
void tuh_btd_set_callbacks(const tuh_btd_callbacks_t* callbacks);

// Dongle was enumerated and is ready for HCI traffic / was removed.
void tuh_btd_set_mount_callbacks(void (*on_mount)(void), void (*on_unmount)(void));

// True once a dongle is mounted.
bool tuh_btd_mounted(void);

// Pause or resume the IN pipes (events/ACL). Starts disabled until
// tuh_btd_rx_enable(true) so that nothing is delivered before BTstack is open.
void tuh_btd_rx_enable(bool enable);

// Abort and re-queue the event/ACL IN transfers (recovery for a stalled link).
void tuh_btd_rx_restart(void);

bool tuh_btd_can_send_cmd(void);
bool tuh_btd_can_send_acl(void);

// Data is copied, the caller's buffer is free on return. Completion is reported
// through on_cmd_sent / on_acl_sent (never synchronously).
bool tuh_btd_send_cmd(const uint8_t* data, uint16_t len);
bool tuh_btd_send_acl(const uint8_t* data, uint16_t len);

// Call regularly from the same loop as tuh_task(). Retries a command that could
// not be queued yet because the control pipe was busy.
void tuh_btd_task(void);

#ifdef __cplusplus
}

#include "tusb.h"
#include "host/usbh.h"
#include "host/usbh_pvt.h"

namespace tuh_btd {
    const usbh_class_driver_t* class_driver();
}
#endif

#endif // _TUH_BTD_H_
