#ifndef _HCI_TRANSPORT_TUH_BTD_H_
#define _HCI_TRANSPORT_TUH_BTD_H_

#include "hci_transport.h"

#ifdef __cplusplus
extern "C" {
#endif

// BTstack HCI transport over the TinyUSB host Bluetooth dongle driver (tuh_btd).
const hci_transport_t* hci_transport_tuh_btd_instance(void);

#ifdef __cplusplus
}
#endif

#endif
