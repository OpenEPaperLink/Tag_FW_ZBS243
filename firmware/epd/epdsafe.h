// OEPL2 additions to the EPD drivers in this directory (copies of OEPL's ssd-var.c / uc-var-42.c): checked reset,
// setup and refresh. OEPL's own headers and signatures stay as they are.
#ifndef _EPDSAFE_H_
#define _EPDSAFE_H_
#include <stdbool.h>
#include <stdint.h>
#define EPD_FAULT_RESET 0x01    // controller did not answer the reset
#define EPD_FAULT_POWER 0x02    // UC: power-on never completed
#define EPD_FAULT_NOSTART 0x04  // refresh did not start (BUSY never went active)
#define EPD_FAULT_TIMEOUT 0x08  // refresh did not finish in time
#define EPD_FAULT_SLEEP 0x10    // deep sleep not confirmed (UC: BUSY stays high)
extern uint8_t __xdata epdFault;  // EPD_FAULT_* bits collected since last cleared
bool epdSetupChecked(void);      // false: the panel did not answer; do not draw
bool drawChecked(void);          // false: the refresh did not start or did not finish
#endif
