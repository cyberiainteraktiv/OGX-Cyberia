#ifndef _BOOTSEL_BUTTON_H_
#define _BOOTSEL_BUTTON_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Reads the BOOTSEL button while the firmware is running (it shares the flash CS pin).
// Briefly locks out the other core, so it needs flash_safe_execute_core_init() on both
// cores. Poll it, don't call it in a tight loop.
bool bootsel_button_pressed(void);

#ifdef __cplusplus
}
#endif

#endif
