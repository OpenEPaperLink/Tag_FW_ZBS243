// Segmented tag (SEG_UK): the firmware update's copier. No external flash, so the new image is staged in internal
// flash pages 31..61 (ota.c) and this copier, run from page 63 (0xFC00), copies the stage over pages 0..30:
//
//   1. page 0 := stage page 0, but with the reset vector replaced by LJMP 0xFC00 (the copier)
//   2. pages 1..30 := stage pages 1..30
//   3. page 0 := stage page 0 as it is
//   4. watchdog reset into the new firmware
//
// From the end of step 1 to the end of step 3 any reset (power cut, watchdog) lands in the copier again, which starts
// over: the stage and the copier are never changed while it runs, so that is always safe. The tag can only be bricked
// (programmer needed) by a power cut during the two writes of page 0 itself (steps 1 and 3), when page 0 is
// erased or half written: two of the 32 page operations.
//
// The copier is position independent (relative jumps only), copied to page 63 right before it runs (the store's
// backup page 62 and the infopage are not touched), and uses XRAM 0xE000-0xE3FF (awake-only RAM) as page buffer.
// Interrupts and the watchdog are off while it runs (the watchdog can still run after a reset, and would cut a resumed
// copy short again and again); the copier ends with a watchdog reset into the new firmware.
#include <stdint.h>

#include "cpu.h"
#include "flash.h"
#include "mem.h"
#include "printf.h"
#include "wdt.h"

#ifdef OTA_TEST_HALT  // test build: the first run stops before page OTA_TEST_HALT of step 2, until a power cut; the
                      // run after it finishes the update
#define STR2(x) #x
#define STR(x) STR2(x)
#define HALT_ASM                                    \
    "	mov   A, B					\n"             \
    "	cjne  A, #0xa5, 00007$		\n"             \
    "	cjne  R3, #1, 00007$			\n"         \
    "	cjne  R0, #" STR(OTA_TEST_HALT) ", 00007$	\n" \
    "00008$:						\n"             \
    "	sjmp  00008$				\n"             \
    "00007$:						\n"
#else
#define HALT_ASM
#endif

#pragma callee_saves prvCopierGet
static uint32_t prvCopierGet(void) __naked {
    __asm__(
        "	mov   DPTR, #00098$			\n"
        "	mov   A, #00099$			\n"
        "	clr   C						\n"
        "	subb  A, DPL				\n"
        "	mov   B, A					\n"
        "	ret							\n"

        "00098$:						\n"
        "	mov   _CLKSPEED, #0x21		\n"
        "	mov   _CFGPAGE, #0x04		\n"
        // watchdog off: after a reset (the copy resumed from the redirected reset vector) it may still run, and would
        // cut every resumed copy short at the same page, forever. A copier that hangs then hangs until a power cycle
        "	mov   _WDTENA, #0				\n"
        "	anl   _WDTCONF, #0x7f		\n"
        "	inc   0x7f					\n"  // trace for the bench: runs since power-up (IRAM 0x7F)
        "	mov   R3, #0				\n"  // step: 0 page 0 redirected, 1 pages 1..30, 2 page 0
        "	mov   R0, #0				\n"  // page

        // stage page R0 (0x7C00 + R0 * 0x400) -> XRAM 0xE000
        "00001$:						\n"
        "	mov   A, R0					\n"
        "	rl    A						\n"
        "	rl    A						\n"
        "	add   A, #0x7c				\n"
        "	mov   R5, A					\n"
        "	mov   R4, #0				\n"
        "	mov   R7, #0xe0				\n"
        "	mov   R6, #0				\n"
        "	mov   R1, #4				\n"
        "	mov   R2, #0				\n"
        "00002$:						\n"
        "	mov   DPL, R4				\n"
        "	mov   DPH, R5				\n"
        "	clr   A						\n"
        "	movc  A, @A+DPTR			\n"
        "	inc   DPTR					\n"
        "	mov   R4, DPL				\n"
        "	mov   R5, DPH				\n"
        "	mov   DPL, R6				\n"
        "	mov   DPH, R7				\n"
        "	movx  @DPTR, A				\n"
        "	inc   DPTR					\n"
        "	mov   R6, DPL				\n"
        "	mov   R7, DPH				\n"
        "	djnz  R2, 00002$			\n"
        "	djnz  R1, 00002$			\n"

        // step 0: the reset vector points at the copier
        "	cjne  R3, #0, 00003$		\n"
        "	mov   DPTR, #0xe000			\n"
        "	mov   A, #0x02				\n"
        "	movx  @DPTR, A				\n"
        "	inc   DPTR					\n"
        "	mov   A, #0xfc				\n"
        "	movx  @DPTR, A				\n"
        "	inc   DPTR					\n"
        "	clr   A						\n"
        "	movx  @DPTR, A				\n"

        // page R0 := XRAM 0xE000 (combined erase + write, as OEPL's updater)
        "00003$:						\n"
        "	clr   A						\n"
        "	orl   _SETTINGS, #0x38		\n"
        "	mov   _FWRTHREE, #0x03		\n"
        "	mov   _FPGNO, R0			\n"
        "	mov   _FWRDSTL, A			\n"
        "	mov   _FWRDSTH, A			\n"
        "	mov   _FWRLENL, #0xff		\n"
        "	mov   _FWRLENH, #0x03		\n"
        "	mov   _FWRSRCL, A			\n"
        "	mov   _FWRSRCH, #0xe0		\n"
        "	orl   _TRIGGER, #0x08		\n"
        "00004$:						\n"
        "	mov   A, _TCON2				\n"
        "	jnb   A.3, 00004$			\n"
        "	anl   _TCON2, #~0x48		\n"
        "	anl   _SETTINGS, #~0x10		\n"
        "	mov   0x7e, R0				\n"  // trace: the last page written (IRAM 0x7E)

        // next: back to the top with an absolute jump into page 63 (the copier runs at 0xFC00), as relative
        // jumps don't reach
        "	cjne  R3, #0, 00005$		\n"
        "	mov   R3, #1				\n"
        "	mov   R0, #1				\n"
        "	sjmp  00011$				\n"
        "00005$:						\n"
        "	cjne  R3, #1, 00006$		\n"
        "	inc   R0					\n"
        "	cjne  R0, #31, 00011$		\n"
        "	mov   R3, #2				\n"
        "	mov   R0, #0				\n"
        "00011$:						\n"
        HALT_ASM
        "	mov   DPTR, #(0xfc00 + 00001$ - 00098$)	\n"
        "	clr   A						\n"
        "	jmp   @A+DPTR				\n"

        // done: watchdog reset into the new firmware
        "00006$:						\n"
        "	mov   _WDTCONF, #0x80		\n"
        "	mov   _WDTENA, #0x01		\n"
        "	mov   A, #0xff				\n"
        "	mov   _WDTRSTVALH, A		\n"
        "	mov   _WDTRSTVALM, A		\n"
        "	mov   _WDTRSTVALL, A		\n"
        "00090$:						\n"
        "	sjmp  00090$				\n"
        "00099$:						\n");
}

void segCopyStart(void) {
    uint32_t info = prvCopierGet();
    uint8_t __code *src = (uint8_t __code *)info;
    uint8_t i, len = info >> 16;
    uint8_t __xdata *dst = awake.updater;
    if (len > sizeof(awake.updater)) wdtDeviceReset();  // can't stage it: reboot on the old firmware instead
    for (i = len; i; i--) *dst++ = *src++;
    if (!flashWrite(0xfc00, awake.updater, len, true)) wdtDeviceReset();
    for (i = 0; i < len; i++) {  // the copier must be exactly what we wrote: a bad one would brick the tag
        uint8_t __xdata b;
        flashRead(0xfc00 + i, &b, 1);
        if (b != awake.updater[i]) wdtDeviceReset();
    }
    IEN_EA = 0;
    __asm__(
        "	mov   B, #0xa5				\n"  // a fresh run (OTA_TEST_HALT stops only this one)
        "	mov   dptr, #0xfc00			\n"
        "	clr   a						\n"
        "	jmp   @a+dptr				\n");
}
