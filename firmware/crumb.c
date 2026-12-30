#include "crumb.h"

#ifdef CRUMBS
#include "printf.h"
#include "soc.h"
#include "timer.h"

#define CRUMB_MAGIC 0xC5A3

// runs before the C start-up clears internal RAM: keep a copy of it (the stack at the reset) in XRAM 0xFE00-0xFEFF
unsigned char __sdcc_external_startup(void) __naked {
    __asm
        mov r0, #0
        mov dptr, #0xFE00
    00001$:
        mov a, @r0
        movx @dptr, a
        inc dptr
        inc r0
        cjne r0, #0, 00001$
        mov dpl, #0
        ret
    __endasm;
}

void crumb(uint8_t where) {
    crumbs.tt[crumbs.pos] = timerGet() >> 16;
    crumbs.trail[crumbs.pos] = where;
    if (++crumbs.pos == CRUMB_N) crumbs.pos = 0;
}

void crumbLoop(void) { crumbs.loops++; }
void crumbScan(void) { crumbs.scans++; }
void crumbMiss(void) { crumbs.misses++; }
void crumbSlept(uint16_t s) { crumbs.upS += s; }

void crumbBoot(void) {
    static uint8_t __xdata i, p;
    if (crumbs.magic == CRUMB_MAGIC) {
        pr("crumbs: loops %lu", crumbs.loops);
        pr(", up %lu s", crumbs.upS);
        pr(", misses %u", crumbs.misses);
        pr(", scans %u", crumbs.scans);
        pr(", arg %02x", crumbs.arg);
        pr(", trail:");
        p = crumbs.pos;
        for (i = 0; i < CRUMB_N; i++) {
            pr(" %02x", crumbs.trail[p]);
            pr("/%02x", crumbs.tt[p]);
            if (++p == CRUMB_N) p = 0;
        }
        pr("\nstack at reset (0x7c..):");
        for (i = 0x7C; i; i++) pr(" %02x", ((uint8_t __xdata *)0xFE00)[i]);
        pr("\n");
    } else {
        pr("crumbs: none\n");
    }
    for (i = 0; i < CRUMB_N; i++) crumbs.trail[i] = 0;
    crumbs.pos = 0;
    crumbs.loops = 0;
    crumbs.upS = 0;
    crumbs.misses = 0;
    crumbs.scans = 0;
    crumbs.arg = 0;
    crumbs.spWhere = 0;
    crumbs.magic = CRUMB_MAGIC;
}
#endif
