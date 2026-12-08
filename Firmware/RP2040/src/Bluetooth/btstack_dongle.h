#ifndef _BTSTACK_DONGLE_H_
#define _BTSTACK_DONGLE_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Sets up BTstack (memory, run loop, HCI over tuh_btd, TLV flash storage).
// Does NOT power on the controller; Bluepad32 does that (uni_init) once a dongle is mounted.
// Call from core1 before the main loop and after the TinyUSB host stack is initialised.
void btstack_dongle_init(void);

// Call from core1 in the same loop as tuh_task(). Runs the BTstack run loop.
void btstack_dongle_task(void);

// True once the dongle was enumerated by TinyUSB.
bool btstack_dongle_present(void);

#ifdef __cplusplus
}
#endif

#endif
