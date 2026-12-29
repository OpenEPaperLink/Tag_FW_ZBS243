#include "entropy.h"

#include "aes.h"
#include "asmUtil.h"
#include "cpu.h"
#include "radio.h"
#include "timer.h"

static __xdata __at(0xDFA3) volatile uint8_t RNG_REG;
static uint8_t __xdata mPool[16];
static uint8_t __xdata mKey[16];
static uint8_t __xdata mFill;

void entropyInit(void) {
    uint8_t i;
    for (i = 0; i < 16; i++) {
        mKey[i] = 0xA5 ^ i;
        mPool[i] = 0;
    }
    mFill = 0;
}

void entropyAdd(uint8_t b) {
    mPool[mFill++] ^= b;
    if (mFill == 16) {
        aesSetKey(mKey);
        aesEnc(mPool);
        mFill = 0;
    }
}

static uint16_t adcRaw(void) {
    uint8_t cfg, h, l;
    uint16_t guard = 0;
    cfg = CFGPAGE;
    CFGPAGE = 4;
    TEMPCFG &= ~0x08;
    while (!(TEMPCFG & 0x08) && --guard);
    h = TEMPRETH;
    l = TEMPRETL;
    CFGPAGE = cfg;
    return ((uint16_t)h << 8) | l;
}

void entropyGather(uint16_t rounds, uint8_t radioOn) {
    uint8_t cfg, ch = 11;
    CLKEN |= 0x80;
    cfg = CFGPAGE;
    CFGPAGE = 4;
    TEMPCFG = 0x81;
    TEMPCAL2 = 0x22;
    TEMPCAL1 = 0x55;
    TEMPCAL4 = 0;
    TEMPCAL3 = 0;
    TEMPCAL6 = 3;
    TEMPCAL5 = 0xff;
    CFGPAGE = cfg;
    while (rounds--) {
        uint16_t v = adcRaw();
        entropyAdd(v);
        entropyAdd(v >> 8);
        entropyAdd(TL0);
        entropyAdd(RNG_REG);
        if (radioOn) {
            entropyAdd(RADIO_currentRSSI);
            if (!(rounds & 63)) {
                radioSetChannel(ch);
                if (++ch > 26) ch = 11;
            }
        }
    }
    CLKEN &= ~0x80;
}

void entropyFinish(uint8_t __xdata *out16) {
    uint8_t i;
    // pad and finalize into out16, then feed the digest back as the new key so earlier outputs cannot be recovered
    entropyAdd(0x80);
    while (mFill) entropyAdd(0);
    xMemCopyShort(out16, mPool, 16);
    aesSetKey(mKey);
    aesEnc(out16);
    for (i = 0; i < 16; i++) mKey[i] ^= out16[i];
    aesSetKey(mKey);
    aesEnc(out16);
}
