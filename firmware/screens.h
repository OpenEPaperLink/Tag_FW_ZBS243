#ifndef _SCREENS_H_
#define _SCREENS_H_
#include <stdint.h>
// Text screens (screens.c); the caller runs the display session (ui.c)
void screenCode(const char __xdata *code, const uint8_t __xdata *mac);  // pairing: 16-letter code, MAC (OTA order)
void screenPaired(uint8_t channel, const uint8_t __xdata *mac);
void screenSleeping(uint8_t week);
#define DIAG_LINES 6
extern char __xdata diagText[DIAG_LINES][24];  // the diagnostics lines, filled by main.c
void screenDiag(void);  // "Diagnostics" and the lines that fit  // power-save; the text moves a little with week, against ghosting
#endif
