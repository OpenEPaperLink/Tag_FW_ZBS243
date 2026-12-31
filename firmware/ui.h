#ifndef _UI_H_
#define _UI_H_
#include <stdbool.h>
#include <stdint.h>
void uiShowCode(const char __xdata *code);  // pairing screen
void uiShowPaired(void);                   // paired, no image yet
// set at pairing: the "paired" screen is drawn once the coordinator has the first check-in (main.c), or not at all
// when an image comes first (image.c); until then the pairing code stays on the screen
extern bool __xdata uiPairedPending;
extern bool __xdata uiImagePending;  // after a power-save: redraw the stored image after the first answered check-in
bool uiSession(bool (*draw)(void));  // run a display session with retries and the failure budget
void uiEpdRetry(void);               // a new image arrived: give a given-up display one more chance
extern uint8_t __xdata uiEpdFails, uiEpdLastFault;  // last failed session's EPD_FAULT_* bits (0x80: unknown)
extern bool __xdata uiEpdOff;
extern uint8_t __xdata uiSleepWeek;        // power-save refresh count (anti-ghosting offset)
extern bool __xdata uiOvlNoSig, uiLowBatt;  // overlay icons: no signal, battery
void uiOverlay(void);                        // draw it (panel set up, image data already sent)
void uiShowDiag(void);                       // diagnostics screen (diagText), full refresh
void uiShowBlank(void);                      // storage mode: white, full refresh
void uiShowSleeping(void);                   // no image: overlay on white
#endif
