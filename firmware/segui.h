#ifndef _SEGUI_H_
#define _SEGUI_H_
// segui.c: the segmented tag's screens and content (SEG_UK builds)
#include <stdbool.h>
#include <stdint.h>
#include "segdisp.h"
extern uint8_t __xdata segDigits[SEG_DIGITS];
extern uint16_t __xdata segIcons;
void segShow(void);       // draw segDigits/segIcons (imageId set by the caller)
bool segShowOk(void);     // the panel shows what was last asked for
void uiCodePage(uint8_t page);  // pairing code page 0 or 1 (after uiShowCode)
uint8_t uiCodePageNow(void);
#endif
