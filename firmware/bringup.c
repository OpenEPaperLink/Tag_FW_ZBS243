// Bring-up test: AES speed, CCM test vector, KDF timing, entropy sources. Output on the UART (115200).
#include <stdint.h>

#include "aes.h"
#include "asmUtil.h"
#include "boardcommon.h"
#include "ccm8.h"
#include "cpu.h"
#include "entropy.h"
#include "power.h"
#include "printf.h"
#include "radio.h"
#include "store.h"
#include "timer.h"
#include "wdt.h"

static __xdata __at(0xDFA3) volatile uint8_t RNG_REG;
static uint8_t __xdata key[16], nonce[13], aad[21], data[40], out[48], blk[16];

static void hex(const uint8_t __xdata *p, uint8_t n) {
    while (n--) pr("%02x", *p++);
    pr("\n");
}

void main(void) {
    uint32_t t;
    uint16_t i;
    setupPortsInitial();
    powerUp(PWR_BASE | PWR_UART);
    timerDelay(TIMER_TICKS_PER_SECOND / 2);
    pr("\nBRINGUP oepl2\n");
    boardGetOwnMac(mSelfMac);
    pr("mac ");
    hex(mSelfMac, 8);
    pr("epoch %u\n", storeBootEpoch());
    pr("paired %d\n", storeLoad());

    for (i = 0; i < 16; i++) key[i] = i;
    for (i = 0; i < 13; i++) nonce[i] = 0x10 + i;
    for (i = 0; i < 21; i++) aad[i] = 0x40 + i;
    for (i = 0; i < 40; i++) data[i] = 0x80 + i;

    aesSetKey(key);
    t = timerGet();
    for (i = 0; i < 1000; i++) aesEnc(blk);
    t = timerGet() - t;
    pr("aes 1000 blocks: %lu ticks\n", t);
    t = timerGet();
    for (i = 0; i < 100; i++) aesSetKey(key);
    t = timerGet() - t;
    pr("keysched x100: %lu ticks\n", t);

    t = timerGet();
    ccmEncrypt(key, nonce, aad, 21, data, 40, out);
    t = timerGet() - t;
    pr("ccm enc (21 aad, 40 data) %lu ticks: ", t);
    hex(out, 48);
    t = timerGet();
    i = ccmDecrypt(key, nonce, aad, 21, out, 40, data);
    t = timerGet() - t;
    pr("ccm dec ok=%u %lu ticks, first %02x\n", i, t, data[0]);
    out[3] ^= 1;
    pr("ccm dec tampered ok=%u\n", ccmDecrypt(key, nonce, aad, 21, out, 40, data));

    // 1024-round KDF as in OEPL2_Protocol spec/02-security.md, code "abcdefghijkmnpq"
    {
        static const char __code code[] = "abcdefghijkmnpq";
        uint8_t __xdata k[16], b[16], x[16];
        uint8_t j;
        for (j = 0; j < 15; j++) k[j] = code[j];
        k[15] = 0;
        for (j = 0; j < 8; j++) b[j] = mSelfMac[j];
        b[8] = 'O'; b[9] = 'E'; b[10] = 'P'; b[11] = 'L'; b[12] = '2'; b[13] = 'K'; b[14] = 'D'; b[15] = 'F';
        t = timerGet();
        for (i = 0; i < 1024; i++) {
            xMemCopyShort(x, b, 16);
            aesSetKey(k);
            aesEnc(x);
            for (j = 0; j < 16; j++) k[j] ^= x[j];
            if (!(i & 255)) wdtPet();
        }
        t = timerGet() - t;
        pr("kdf %lu ticks: ", t);
        hex(k, 16);
    }

    pr("rng:");
    for (i = 0; i < 24; i++) pr(" %02x", RNG_REG);
    pr("\n");
    entropyInit();
    t = timerGet();
    entropyGather(256, 0);
    t = timerGet() - t;
    entropyFinish(blk);
    pr("entropy 256 rounds %lu ticks: ", t);
    hex(blk, 16);
    pr("DONE\n");
    while (1) {
        wdtPet();
        timerDelay(TIMER_TICKS_PER_SECOND);
    }
}
