#ifndef _IDENT_H_
#define _IDENT_H_
#include <stdbool.h>
#include <stdint.h>
// IDENTIFY / associate: a TLV description of this tag (OEPL2_Protocol spec/07-identify.md), sent in up to 8 sealed parts.
extern uint32_t __xdata identEepromSize;
bool identSend(void);  // radio must be off; returns true when the AP acknowledged every part
#endif
