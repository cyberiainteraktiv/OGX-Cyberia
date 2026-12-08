#include "btstack_config.h"
#include "btstack_memory.h"
#include "btstack_run_loop.h"
#include "btstack_tlv.h"
#include "btstack_tlv_flash_bank.h"
#include "ble/le_device_db_tlv.h"
#include "classic/btstack_link_key_db_tlv.h"
#include "hci.h"

#include "pico/async_context_poll.h"
#include "pico/btstack_flash_bank.h"
#include "pico/btstack_run_loop_async_context.h"

#include "Bluetooth/btstack_dongle.h"
#include "Bluetooth/hci_transport_tuh_btd.h"
#include "USBHost/HostDriver/BluetoothDongle/tuh_btd.h"

static async_context_poll_t context_poll;
static async_context_t* context;

static void setup_tlv(void) {
    static btstack_tlv_flash_bank_t tlv_context;
    const hal_flash_bank_t* flash_bank = pico_flash_bank_instance();
    const btstack_tlv_t* tlv = btstack_tlv_flash_bank_init_instance(&tlv_context, flash_bank, NULL);

    btstack_tlv_set_instance(tlv, &tlv_context);
#ifdef ENABLE_CLASSIC
    hci_set_link_key_db(btstack_link_key_db_tlv_get_instance(tlv, &tlv_context));
#endif
#ifdef ENABLE_BLE
    le_device_db_tlv_configure(tlv, &tlv_context);
#endif
}

void btstack_dongle_init(void) {
    async_context_poll_init_with_defaults(&context_poll);
    context = &context_poll.core;

    btstack_memory_init();
    btstack_run_loop_init(btstack_run_loop_async_context_get_instance(context));
    hci_init(hci_transport_tuh_btd_instance(), NULL);
    setup_tlv();
}

void btstack_dongle_task(void) {
    tuh_btd_task();
    async_context_poll(context);
}

bool btstack_dongle_present(void) {
    return tuh_btd_mounted();
}
