#include "net.h"

#include "asmUtil.h"
#include "ccm8.h"
#include "crumb.h"
#include "power.h"
#include "printf.h"
#include "radio.h"
#include "store.h"
#include "oepl-definitions.h"
#include "tagtype.h"
#include "timer.h"
#include "wdt.h"

uint8_t radioRxQueued(void);

uint32_t __xdata netCtr;
uint8_t __xdata netBody[100];
uint8_t __xdata netBodyLen;
uint8_t __xdata netSrc[8];
uint8_t __xdata netType;
int8_t __xdata netRssi;
uint8_t __xdata netLqi;
uint8_t __xdata netChannel;
uint8_t __xdata netAp[8];   // the AP we talk to
uint8_t __xdata netKa[16];  // and our key with it

static uint8_t __xdata mTx[128];  // [phy len][frame]
static uint8_t __xdata mRx[128];  // copy of the frame netReceive accepted
static uint8_t __xdata mRxLen;
static uint8_t __xdata mSeq;
static uint8_t __xdata mNonce[13];

extern uint8_t __xdata radioChannel;

void netSetChannel(uint8_t ch) {
    netChannel = ch;
    radioChannel = ch;
    radioSetChannel(ch);
}

static uint8_t header(const uint8_t __xdata *dst) {
    uint8_t __xdata *p = mTx + 1;
    uint8_t i;
    p[0] = 0x41;
    p[1] = dst ? 0xCC : 0xC8;
    p[2] = ++mSeq;
    p[3] = OEPL2_PAN & 0xFF;
    p[4] = OEPL2_PAN >> 8;
    if (dst) {
        for (i = 0; i < 8; i++) p[5 + i] = dst[i];
        p += 13;
    } else {
        p[5] = 0xFF;
        p[6] = 0xFF;
        p += 7;
    }
    for (i = 0; i < 8; i++) p[i] = mSelfMac[i];
    return dst ? 21 : 15;
}

static bool send(uint8_t flen) {
    mTx[0] = flen + 2;  // + FCS
    return radioTx(mTx);
}

uint8_t __xdata netJoinRejects;

bool netSendJoinReq(void) {
    uint8_t h = header(0);
    uint8_t __xdata *p = mTx + 1 + h;
    p[0] = MSG_JOIN_REQ;
    p[1] = 2;  // protocol
    p[2] = HW_TYPE;
    p[3] = FW_VERSION & 0xFF;
    p[4] = FW_VERSION >> 8;
#if defined(SCREEN_WIDTH)
    // OEPL tagtype width/height are the panel's native (portrait) dimensions
    p[5] = SCREEN_WIDTH & 0xFF;
    p[6] = SCREEN_WIDTH >> 8;
    p[7] = SCREEN_HEIGHT & 0xFF;
    p[8] = SCREEN_HEIGHT >> 8;
    p[9] = 3;  // BWR
#else  // segmented: no pixels
    p[5] = p[6] = p[7] = p[8] = 0;
    p[9] = 2;
#endif
    p[10] = 1;
    p[11] = netJoinRejects;  // the coordinator sees a wrong code from this going up
    return send(h + 12);
}

static void makeNonce(const uint8_t __xdata *src, uint32_t ctr, uint8_t keyId) {
    xMemCopy8(mNonce, src);
    mNonce[8] = ctr;
    mNonce[9] = ctr >> 8;
    mNonce[10] = ctr >> 16;
    mNonce[11] = ctr >> 24;
    mNonce[12] = keyId;
}

static uint32_t nextCtr(void) {
    uint32_t ctr = netCtr++;
    if (!(uint16_t)netCtr) {  // low half wrapped: a new epoch, or a reboot (the boot decides what to do)
        uint16_t e = storeBootEpoch();
        CRUMB(0xF2);
        if (e >= EPOCH_USED_UP) wdtDeviceReset();
        netCtr = (uint32_t)e << 16;
    }
    return ctr;
}

static uint8_t __xdata mSealedLen;

uint32_t netSeal(uint8_t type, const uint8_t __xdata *dst, const uint8_t __xdata *key, uint8_t keyId,
                 const uint8_t __xdata *body, uint8_t len) {
    static uint32_t __xdata ctr;
    uint8_t h = header(dst);
    uint8_t __xdata *p = mTx + 1 + h;
    ctr = nextCtr();
    p[0] = type;
    p[1] = ctr;
    p[2] = ctr >> 8;
    p[3] = ctr >> 16;
    p[4] = ctr >> 24;
    makeNonce(mSelfMac, ctr, keyId);
    ccmEncrypt(key, mNonce, mTx + 1, h + 5, body, len, p + 5);
    mSealedLen = h + 5 + len + CCM_MIC_LEN;
    return ctr;
}

bool netSendSealed(void) { return send(mSealedLen); }

uint32_t netSendSecure(uint8_t type, const uint8_t __xdata *dst, const uint8_t __xdata *key, uint8_t keyId,
                       const uint8_t __xdata *body, uint8_t len) {
    uint32_t ctr = netSeal(type, dst, key, keyId, body, len);
    netSendSealed();
    return ctr;
}

uint32_t netSendDiscover(void) {
    uint8_t h = header(0);
    uint8_t __xdata *p = mTx + 1 + h;
    uint32_t ctr = nextCtr();
    p[0] = MSG_DISCOVER;
    p[1] = ctr;
    p[2] = ctr >> 8;
    p[3] = ctr >> 16;
    p[4] = ctr >> 24;
    p[5] = 0;
    send(h + 6);
    return ctr;
}

// validate a raw frame; returns the payload offset (21) or 0
static uint8_t check(const uint8_t __xdata *f, uint8_t len) {
    uint8_t i;
    if (len < 22 || (f[0] & ~0x20) != 0x41 || f[1] != 0xCC) return 0;  // 0x61: ACK requested
    if (f[3] != (OEPL2_PAN & 0xFF) || f[4] != (OEPL2_PAN >> 8)) return 0;
    for (i = 0; i < 8; i++)
        if (f[5 + i] != mSelfMac[i]) return 0;
    return 21;
}

// The queue readers below always release what they took: a reader that returned without releasing left the entry at
// the head, and the drain loops (while (netQueued()) ...) then spun until the watchdog. Only an empty queue returns
// nothing taken; an entry with a length the RX interrupt never stores is dropped like a frame for someone else.
uint8_t netTakeQueued(void) {
    const uint8_t __xdata *f;
    int8_t len;
    uint8_t off;
    if (!radioRxQueued()) return 0;
    len = radioRxDequeuePktGet((const void __xdata * __xdata *)&f, &netLqi, &netRssi);
    off = len > 0 ? check(f, len) : 0;
    if (!off) {
        radioRxDequeuedPktRelease();
        return 0xFF;  // something, but not for us
    }
    xMemCopyShort(mRx, f, len);
    mRxLen = len;
    radioRxDequeuedPktRelease();
    xMemCopy8(netSrc, mRx + 13);
    netType = mRx[off];
    if (netType < 0x40) {
        if (len - off - 1 > sizeof(netBody)) return 0xFF;  // a plain frame longer than any we use
        netBodyLen = len - off - 1;
        xMemCopyShort(netBody, mRx + off + 1, netBodyLen);
    }
    return netType;
}

uint8_t netReceive(uint16_t ms) {
    uint32_t start = timerGet(), lim = (uint32_t)ms * TIMER_TICKS_PER_MS;
    do {
        uint8_t t = netTakeQueued();
        if (t && t != 0xFF) return t;
    } while (timerGet() - start < lim);
    return 0;
}

static bool openFrame(uint8_t __xdata *f, uint8_t len, const uint8_t __xdata *key, uint8_t keyId) {
    uint32_t ctr;
    uint8_t dlen;
    if (len < 21 + 5 + CCM_MIC_LEN) return false;
    dlen = len - 21 - 5 - CCM_MIC_LEN;
    if (dlen > sizeof(netBody)) return false;
    ctr = f[22] | ((uint32_t)f[23] << 8) | ((uint32_t)f[24] << 16) | ((uint32_t)f[25] << 24);
    makeNonce(f + 13, ctr, keyId);
    if (!ccmDecrypt(key, mNonce, f, 26, f + 26, dlen, netBody)) return false;
    netBodyLen = dlen;
    return true;
}

bool netOpen(const uint8_t __xdata *key, uint8_t keyId) { return openFrame(mRx, mRxLen, key, keyId); }

uint8_t netQueued(void) { return radioRxQueued(); }

bool netOpenQueued(const uint8_t __xdata *key, uint8_t keyId) {
    uint8_t __xdata *f;
    bool ok = false;
    int8_t len;
    if (!radioRxQueued()) return false;
    len = radioRxDequeuePktGet((const void __xdata * __xdata *)&f, &netLqi, &netRssi);
    if (len > 0 && check(f, len) && f[21] >= 0x40) {
        netType = f[21];
        xMemCopy8(netSrc, f + 13);
        ok = openFrame(f, len, key, keyId);
    }
    radioRxDequeuedPktRelease();
    return ok;
}

uint32_t rd32(const uint8_t __xdata *p) {
    uint32_t v;
    ((uint8_t *)&v)[0] = p[0];
    ((uint8_t *)&v)[1] = p[1];
    ((uint8_t *)&v)[2] = p[2];
    ((uint8_t *)&v)[3] = p[3];
    return v;
}

uint16_t rd16(const uint8_t __xdata *p) { return p[0] | ((uint16_t)p[1] << 8); }

void wr32(uint8_t __xdata *p, uint32_t v) {
    p[0] = ((uint8_t *)&v)[0];
    p[1] = ((uint8_t *)&v)[1];
    p[2] = ((uint8_t *)&v)[2];
    p[3] = ((uint8_t *)&v)[3];
}

bool elapsed(uint32_t start, uint16_t ms) { return timerGet() - start >= (uint32_t)ms * TIMER_TICKS_PER_MS; }

uint8_t netNextQueued(const uint8_t __xdata *key, uint8_t keyId) {
    uint8_t __xdata *f;
    uint8_t type = 0;
    int8_t len;
    if (!radioRxQueued()) return 0;
    len = radioRxDequeuePktGet((const void __xdata * __xdata *)&f, &netLqi, &netRssi);
    if (len > 0 && check(f, len)) {
        type = f[21];
        xMemCopy8(netSrc, f + 13);
        if (type >= 0x40) {
            if (!openFrame(f, len, key, keyId)) type = 0;
        } else if (len - 22 > sizeof(netBody)) {
            type = 0;  // a plain frame longer than any we use: it would overrun netBody
        } else {
            netBodyLen = len - 22;
            xMemCopyShort(netBody, f + 22, netBodyLen);
        }
    }
    radioRxDequeuedPktRelease();
    netType = type;
    return type;
}
