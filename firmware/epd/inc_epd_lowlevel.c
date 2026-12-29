#pragma callee_saves epdBusyWait
static bool epdBusyWait(uint32_t timeout) {
    uint32_t __xdata start = timerGet();

    while (timerGet() - start < timeout) {
#ifdef EPD_POLARITY_SSD
        if (!P2_1)
#else
        if (P2_1)
#endif
            return true;
    }
    return false;
}

static bool epdWaitUntilBusy(uint32_t timeout) {
    uint32_t __xdata start = timerGet();

    while (timerGet() - start < timeout) {
#ifdef EPD_POLARITY_SSD
        if (P2_1)
#else
        if (!P2_1)
#endif
            return true;
    }
#ifdef DEBUGEPD
    pr("Waited until the EPD would start doing anything, timeout %lu ticks :(\n", timerGet() - start);
#endif
    return false;
}

void epdWrite(uint8_t reg, uint8_t len, ...) {
    va_list valist;
    va_start(valist, len);
    markCommand();
    epdSelect();
    epdSend(reg);
#ifdef EPD_POLARITY_SSD
    markData();
    for (uint8_t i = 0; i < len; i++) {
        spiTXByte(va_arg(valist, int));
    }
    epdDeselect();
#else
    epdDeselect();
    markData();
    for (uint8_t i = 0; i < len; i++) {
        epdSelect();
        epdSend(va_arg(valist, int));
        epdDeselect();
    }
#endif
    va_end(valist);
}

// OEPL2: a reset only counts when the controller visibly answers (measured on our panels, see README):
//  - SSD16xx: no visible BUSY pulse on the hardware reset, so a software reset (0x12) must raise BUSY within 2 ms
//    and drop it within 10 ms (measured 1.2-1.5 ms);
//  - UC81xx: BUSY is active (low) while reset is held and must release within 5 ms (measured 14 us).
// Up to 5 attempts with growing reset pulses; a panel that never answers is reported, not driven.
uint8_t __xdata epdFault;  // EPD_FAULT_* bits of the last display session

static bool epdReset() {
    static const uint8_t __code pulseMs[5] = {1, 5, 10, 25, 50};
    uint8_t i;
    bool held;
    for (i = 0; i < 5; i++) {
        P2_0 = 0;
        timerDelay(TIMER_TICKS_PER_MS * pulseMs[i]);
#ifdef EPD_POLARITY_SSD
        P2_0 = 1;
        timerDelay(TIMER_TICKS_PER_MS * pulseMs[i]);
        if (!epdBusyWait(TIMER_TICKS_PER_MS * 100)) continue;  // must be idle first
        epdWrite(CMD_SOFT_RESET, 0);
        if (!epdWaitUntilBusy(TIMER_TICKS_PER_MS * 2)) continue;  // must react...
        if (!epdBusyWait(TIMER_TICKS_PER_MS * 10)) continue;      // ...and finish
        epdWrite(CMD_SOFT_RESET2, 0);
        epdBusyWait(TIMER_TICKS_PER_MS * 5);
        return true;
#else
        held = !P2_1;  // UC: busy while held in reset
        P2_0 = 1;
        if (!held || !epdBusyWait(TIMER_TICKS_PER_MS * 5)) continue;
        timerDelay(TIMER_TICKS_PER_MS * pulseMs[i]);
        return true;
#endif
    }
    epdFault |= EPD_FAULT_RESET;
    pr("epd: no answer to reset\n");
    return false;
}
static void commandReadBegin(uint8_t cmd) {
    epdSelect();
    markCommand();
    spiByte(cmd);  // dump LUT

    P0DIR = (P0DIR & ~(1 << 0)) | (1 << 1);
    P0 &= ~(1 << 0);
    P0FUNC &= ~((1 << 0) | (1 << 1));
    P2_2 = 1;
}
static void commandReadEnd() {
    // set up pins for spi (0.0,0.1,0.2)
    P0FUNC |= (1 << 0) | (1 << 1);
    epdDeselect();
}
#pragma callee_saves epdReadByte
static uint8_t epdReadByte() {
    uint8_t val = 0, i;

    for (i = 0; i < 8; i++) {
        P0_0 = 1;
        __asm__("nop\nnop\nnop\nnop\nnop\nnop\n");
        val <<= 1;
        if (P0_1)
            val++;
        P0_0 = 0;
        __asm__("nop\nnop\nnop\nnop\nnop\nnop\n");
    }

    return val;
}
