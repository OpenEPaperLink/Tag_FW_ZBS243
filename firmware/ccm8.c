#include "ccm8.h"

#include "aes.h"
#include "asmUtil.h"

static uint8_t __xdata mX[16];   // CBC-MAC state
static uint8_t __xdata mS[16];   // counter block / keystream
static uint8_t __xdata mFill;

static void cbcStart(const uint8_t __xdata *nonce, uint8_t alen, uint8_t dlen) {
    mX[0] = (alen ? 0x40 : 0) | (((CCM_MIC_LEN - 2) / 2) << 3) | (2 - 1);
    xMemCopyShort(mX + 1, nonce, CCM_NONCE_LEN);
    mX[14] = 0;
    mX[15] = dlen;
    aesEnc(mX);
    mFill = 0;
}

static void cbcBytes(const uint8_t __xdata *p, uint8_t n) {
    while (n--) {
        mX[mFill++] ^= *p++;
        if (mFill == 16) {
            aesEnc(mX);
            mFill = 0;
        }
    }
}

static void cbcPad(void) {
    if (mFill) {
        aesEnc(mX);
        mFill = 0;
    }
}

static void cbcAadData(const uint8_t __xdata *aad, uint8_t alen, const uint8_t __xdata *data, uint8_t dlen) {
    if (alen) {
        mX[0] ^= 0;  // length, 2 bytes big endian (alen < 256)
        mX[1] ^= alen;
        mFill = 2;
        cbcBytes(aad, alen);
        cbcPad();
    }
    cbcBytes(data, dlen);
    cbcPad();
}

static void ctrBlock(const uint8_t __xdata *nonce, uint8_t i) {
    mS[0] = 2 - 1;
    xMemCopyShort(mS + 1, nonce, CCM_NONCE_LEN);
    mS[14] = 0;
    mS[15] = i;
    aesEnc(mS);
}

static void ctrCrypt(const uint8_t __xdata *nonce, const uint8_t __xdata *in, uint8_t n, uint8_t __xdata *out) {
    uint8_t i = 1, j;
    while (n) {
        uint8_t now = n > 16 ? 16 : n;
        ctrBlock(nonce, i++);
        for (j = 0; j < now; j++) *out++ = *in++ ^ mS[j];
        n -= now;
    }
}

// The second half of the last CCM run's S0 block (the first half masks the MIC). For a CHECKIN this is a secret
// that only the AP (with Ka) can produce: it authenticates the short "nothing for you" ACK at no AES cost.
void ccmS0Tail(uint8_t __xdata *out) { xMemCopy8(out, mS + 8); }

void ccmEncrypt(const uint8_t __xdata *key, const uint8_t __xdata *nonce, const uint8_t __xdata *aad, uint8_t alen,
                const uint8_t __xdata *data, uint8_t dlen, uint8_t __xdata *out) {
    uint8_t j;
    aesSetKey(key);
    cbcStart(nonce, alen, dlen);
    cbcAadData(aad, alen, data, dlen);
    ctrCrypt(nonce, data, dlen, out);
    ctrBlock(nonce, 0);
    for (j = 0; j < CCM_MIC_LEN; j++) out[dlen + j] = mX[j] ^ mS[j];
}

bool ccmDecrypt(const uint8_t __xdata *key, const uint8_t __xdata *nonce, const uint8_t __xdata *aad, uint8_t alen,
                const uint8_t __xdata *in, uint8_t dlen, uint8_t __xdata *out) {
    uint8_t j, diff = 0;
    uint8_t __xdata mic[CCM_MIC_LEN];
    aesSetKey(key);
    xMemCopyShort(mic, in + dlen, CCM_MIC_LEN);
    ctrCrypt(nonce, in, dlen, out);
    cbcStart(nonce, alen, dlen);
    cbcAadData(aad, alen, out, dlen);
    ctrBlock(nonce, 0);
    for (j = 0; j < CCM_MIC_LEN; j++) diff |= mic[j] ^ mX[j] ^ mS[j];
    return diff == 0;
}

void aesBlock(const uint8_t __xdata *key, uint8_t __xdata *block) {
    aesSetKey(key);
    aesEnc(block);
}
