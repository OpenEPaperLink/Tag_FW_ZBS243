#ifndef _SCREENS_H_
#define _SCREENS_H_
#include <stdint.h>
// Text screens (screens.c); the caller runs the display session (ui.c)
void screenCode(const char __xdata *code, const uint8_t __xdata *mac);  // pairing: 16-letter code, MAC (OTA order)
void screenPaired(uint8_t channel, const uint8_t __xdata *mac);
void screenSleeping(uint8_t week);  // power-save; the text moves a little with week, against ghosting
#endif
