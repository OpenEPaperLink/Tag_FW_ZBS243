// Debug breadcrumbs (make EXTRA=-DCRUMBS): the last places the firmware passed, kept in XRAM that neither a
// watchdog reset nor the C start-up code clears, and printed at the next boot. Release builds compile them out.
#ifndef _CRUMB_H_
#define _CRUMB_H_

#include <stdint.h>

#ifdef CRUMBS
#define CRUMB_N 48
struct Crumbs {
    uint16_t magic;
    uint8_t pos;
    uint8_t trail[CRUMB_N];
    uint8_t tt[CRUMB_N];  // timerGet() bits 16..23 at each crumb (~49 ms units)
    uint16_t irq1, irq2;  // RF interrupts taken (wrap)
    uint32_t loops;    // run-mode loop passes
    uint32_t upS;      // seconds slept in run mode (the tag's own clock)
    uint16_t misses;   // check-ins without an answer
    uint16_t scans;
    uint8_t arg;       // a value the last crumb noted (e.g. a queue count)
    uint8_t spMax;     // highest stack pointer seen (crumbs and radio interrupts); the stack ends at 0xFF
    uint8_t spWhere;   // the crumb (or 0xE1/0xE2 = RF interrupt 1/2) where it was seen
};
#define CRUMB_ADDR 0xFF00  // above everything the linker places (fw.mem: EXTERNAL RAM ends below 0xFA00)
static __xdata __at(CRUMB_ADDR) struct Crumbs crumbs;
void crumb(uint8_t where);
void crumbBoot(void);
void crumbLoop(void);
void crumbScan(void);
void crumbMiss(void);
void crumbSlept(uint16_t s);  // print what the previous run left, then start a fresh trail
#define CRUMB(x) crumb(x)
// in an interrupt: no call, just the stack pointer
#define CRUMB_SP(w) do { if (SP > crumbs.spMax) { crumbs.spMax = SP; crumbs.spWhere = (w); } } while (0)
#define CRUMB_ARG(v) (crumbs.arg = (v))
#define CRUMB_DO(s) s
#else
#define CRUMB(x)
#define CRUMB_SP(w)
#define CRUMB_ARG(v)
#define CRUMB_DO(s)
#endif

#endif
