// BATT_PROBE builds only: battery-monitor candidates, measured at every check-in and sent as CHECKIN TLV 03:
//   cmpIdle[4] cmpLoad[4]  DFE6 comparator, bit t = "below threshold t" (0..31), idle / with the radio receiving
//   tempRaw22(2) tempRaw02(2)  raw temperature-ADC sum of 8 samples, TEMPCAL2 = 0x22 (OEPL) / 0x02 (other gain)
//   epdMv(2)  the panel controller's battery reading;  dfe6(1) its value before;  0xB1 marker
//   txThr(1) txN(1)  DFE6 tracked at the end of each transmission (one threshold per frame, +-1 per result)
//   epdScan[4] epdN(1)  full DFE6 scan 3 s into the last display refresh (booster running), refresh count
#ifdef BATT_PROBE
#include <stdint.h>
#include <string.h>

#include "asmUtil.h"
#include "cpu.h"
#include "power.h"
#include "radio.h"
#include "timer.h"

static __xdata __at(0xDFE6) volatile uint8_t BATTCMP;
uint8_t __xdata probeTxThr = 0xFF, probeTxN;  // used in radio.c
static uint8_t __xdata probeEpd[4], probeEpdN;

void battProbeTxStart(void) {  // before a transmission
    if (probeTxThr != 0xFF) BATTCMP = (probeTxThr & 0x1F) | 0x20;
}
void battProbeTxEnd(void) {  // straight after it
    if (probeTxThr == 0xFF) return;
    if (BATTCMP & 0x40) { if (probeTxThr) probeTxThr--; }
    else if (probeTxThr < 31) probeTxThr++;
    probeTxN++;
}

static uint8_t below(uint8_t t) {
    BATTCMP = (t & 0x1F) | 0x20;
    timerDelay(TIMER_TICKS_PER_SECOND / 2000);
    return (BATTCMP & 0x40) ? 1 : 0;
}

static void cmpScan(uint8_t __xdata *out) {
    uint8_t t;
    for (t = 0; t < 32; t++)
        if (below(t)) out[t >> 3] |= 1 << (t & 7);
}

static uint16_t tempRaw(uint8_t cal2) {
    uint16_t sum = 0;
    uint8_t i, pg, h, l;
    CLKEN |= 0x80;
    pg = CFGPAGE;
    CFGPAGE = 4;
    TEMPCFG = 0x81;
    TEMPCAL2 = cal2;
    TEMPCAL1 = 0x55;
    TEMPCAL4 = 0;
    TEMPCAL3 = 0;
    TEMPCAL6 = 3;
    TEMPCAL5 = 0xff;
    TEMPCFG &= ~0x08;
    CFGPAGE = pg;
    IEN1 &= ~0x10;
    for (i = 0; i < 9; i++) {
        IEN1 |= 0x10;
        while (IEN1 & 0x10);  // the ISR (temperature.c) clears it when the conversion is done
        pg = CFGPAGE;
        CFGPAGE = 4;
        h = TEMPRETH;
        l = TEMPRETL;
        CFGPAGE = pg;
        if (i) sum += ((uint16_t)mathPrvU8bitswap(h) << 2) + ((l & 1) ? 2 : 0) + ((l & 2) ? 1 : 0);
        timerDelay(TIMER_TICKS_PER_SECOND / 10000);
    }
    CLKEN &= ~0x80;
    return sum;
}

void battProbeEpd(void) {  // in the refresh, after it started: 3 s in, then a full scan
    uint8_t i;
    timerDelay(TIMER_TICKS_PER_SECOND * 3);
    for (i = 0; i < 4; i++) probeEpd[i] = 0;
    cmpScan(probeEpd);
    probeEpdN++;
}

void battProbe(uint8_t __xdata *out) {
    uint8_t saved = BATTCMP, t;
    uint16_t v;
    memset(out, 0, 23);
    cmpScan(out);
    powerUp(PWR_RADIO);
    radioRxEnable(true, true);
    timerDelay(TIMER_TICKS_PER_MS * 5);
    cmpScan(out + 4);
    powerDown(PWR_RADIO);
    if (probeTxThr == 0xFF) {  // start tracking at the receive reading
        for (t = 0; t < 31 && !(out[4 + (t >> 3)] & (1 << (t & 7))); t++);
        probeTxThr = t;
    }
    BATTCMP = saved & 0x3F;
    v = tempRaw(0x22);
    out[8] = v;
    out[9] = v >> 8;
    v = tempRaw(0x02);
    out[10] = v;
    out[11] = v >> 8;
    v = readBatteryMv();
    out[12] = v;
    out[13] = v >> 8;
    out[14] = saved;
    out[15] = 0xB1;
    out[16] = probeTxThr;
    out[17] = probeTxN;
    for (t = 0; t < 4; t++) out[18 + t] = probeEpd[t];
    out[22] = probeEpdN;
}
#endif
