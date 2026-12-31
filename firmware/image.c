// Image transfer into EEPROM (OEPL2_Protocol spec/08-images.md) and drawing it: raw 1/2 bpp or G5-compressed.
#include "image.h"

#include "aes.h"
#include "asmUtil.h"
#include "ccm8.h"
#ifndef SEG_UK  // the segmented tag (no external flash) uses only the transfer, for firmware into internal flash
#include "eeprom.h"
#include "g5dec.h"
#endif
#include "mem.h"
#include "net.h"
#include "nfc.h"
#include "power.h"
#include "printf.h"
#ifndef SEG_UK
#include "screen.h"
#endif
#include "ui.h"
#include "ota.h"
#include "store.h"
#ifndef SEG_UK
#include "tagtype.h"
#endif
#include "timer.h"
#include "wdt.h"
#include "crumb.h"

#ifndef SEG_UK
#define PLANE_SIZE ((uint16_t)((uint32_t)SCREEN_WIDTH * SCREEN_HEIGHT / 8))  // 32-bit: 400 x 300 overflows 16 bits
#define DATATYPE_RAW_1BPP 0x20
#define DATATYPE_RAW_2BPP 0x21
#define DATATYPE_G5 0x31

struct ImgHdr {
    uint8_t magic[4];
    uint32_t id;
    uint32_t size;
    uint8_t type;
};

uint32_t __xdata imageId;
static uint8_t __xdata mType;

void imageInit(void) {
    struct ImgHdr __xdata h;
    eepromRead(IMG_HDR_ADDR, &h, sizeof(h));
    if (h.magic[0] == 'O' && h.magic[1] == 'P' && h.magic[2] == '2' && h.magic[3] == 'I') {
        imageId = h.id;
        mType = h.type;
    } else
        imageId = 0;
}

void imageForget(void) {  // storage mode: no stored image after the next boot
    powerUp(PWR_EEPROM);
    eepromErase(IMG_HDR_ADDR, 1);
    powerDown(PWR_EEPROM);
    imageId = 0;
}
#endif

static uint8_t popcount16(uint16_t v) {
    uint8_t n = 0;
    while (v) {
        n += v & 1;
        v >>= 1;
    }
    return n;
}

// ---- transfer ---------------------------------------------------------------------------------------------------
#define PART_SIZE 80      // 5 AES blocks: parts stay 16-byte aligned for the incremental block MAC
#define BURST 13          // parts per request; we have 16 radio buffers
#define GAPQ_AUTH 0       // measured (bench_gap.py, 27 Dec): no loss even back to back; the 13-part burst fits our
                          // 16 RX buffers and the block MAC, not the radio, sets the pace. Re-run after protocol changes
#define BLOCK_SHIFT 10    // 1 KB blocks (scratch1k)

static uint32_t __xdata mId, mFirstCtr;
static uint16_t __xdata mWant, mBlock, mBlockLen;
static uint8_t __xdata mParts, mAuthOnly, mHaveMac, mMacNext;
static uint8_t __xdata mX[16];        // running CBC-MAC of the current block
uint16_t __xdata imageRequests;       // BLOCK_REQs of the last transfer
uint16_t __xdata imageWaits;          // BLOCK_WAITs answered by listening on, last transfer
static const uint8_t __xdata *mKey;
static uint8_t __xdata mKmac[16];      // block MAC key = AES(Kt, "OEPL2-BLOCK-MAC\0")
static uint8_t __xdata mBlockMac[8];   // as announced in the parts of the current block

static void request(void) {
    uint8_t __xdata body[19];
    uint8_t i;
    imageRequests++;
    wr32(body, mId);
    body[4] = mBlock;
    body[5] = mBlock >> 8;
    body[6] = BLOCK_SHIFT;
    body[7] = PART_SIZE;
    body[8] = BURST;
    body[9] = mAuthOnly ? GAPQ_AUTH : 0;
    body[10] = 1;  // parts with MAC-level ACK: the AP retries lost ones itself
    body[11] = mWant;
    body[12] = mWant >> 8;
    for (i = 13; i < 19; i++) body[i] = 0;
    netSendSecure(MSG_BLOCK_REQ, netAp, mKey, KEYID_TAG, body, 19);
}

// CBC-MAC over B0 | block data, advanced part by part as parts arrive in order
static void macStart(void) {
    wr32(mX, mId);
    mX[4] = mBlock;
    mX[5] = mBlock >> 8;
    mX[6] = mBlockLen;
    mX[7] = mBlockLen >> 8;
    mX[8] = 'O'; mX[9] = 'P'; mX[10] = '2'; mX[11] = 'B'; mX[12] = 'L'; mX[13] = 'K'; mX[14] = 'M'; mX[15] = 'C';
    aesSetKey(mKmac);
    aesEnc(mX);
    mMacNext = 0;
}

static void macAdvance(void) {
    bool keySet = false;
    while (mMacNext < mParts && !(mWant & (1u << mMacNext))) {
        uint16_t o = (uint16_t)mMacNext * PART_SIZE, end = o + PART_SIZE;
        uint8_t i;
        if (end > mBlockLen) end = mBlockLen;
        if (!keySet) {
            aesSetKey(mKmac);  // a CCM operation in between may have changed the key schedule
            keySet = true;
        }
        for (; o < end; o += 16) {
            for (i = 0; i < 16; i++)
                if (o + i < end) mX[i] ^= scratch1k[o + i];
            aesEnc(mX);
        }
        mMacNext++;
    }
}

static void drain(void);
static uint16_t __xdata mWaitMs;  // the AP answered BLOCK_WAIT: it owes us this block within this many ms

// wait for the burst: all wanted parts in (or queued), win ms of silence, or 400 ms (win + 100 when longer).
// Authenticated parts are taken and MACed while the burst is still arriving. A BLOCK_WAIT ends it early, so the
// caller can listen for the deferred burst.
static void collect(uint16_t win) {
    uint32_t t = timerGet(), last = t;
    CRUMB(0x78);
    uint16_t cap = win + 100 > 400 ? win + 100 : 400, before;
    uint8_t seen = 0, need = popcount16(mWant);
    if (need > BURST) need = BURST;
    while (!elapsed(t, cap)) {
        if (mAuthOnly) {
            if (netQueued()) {
                before = mWant;
                drain();
                macAdvance();
                last = timerGet();
                if (mWant != before) win = 30;  // parts are coming: the usual end-of-burst silence from now on
            }
            if (!mWant || mWaitMs) break;
            if (elapsed(last, win)) break;
            continue;
        }
#ifndef SEG_UK  // (firmware comes authenticated only: PART_AUTH)
        uint8_t q = netQueued();
        if (q != seen) {
            seen = q;
            last = timerGet();
            win = 30;
        }
        if (q >= need) break;
        if ((seen || win > 30) && elapsed(last, win)) break;
#endif
    }
}

static void takePart(uint8_t part, const uint8_t __xdata *data, uint8_t len) {
    if (part >= mParts || !(mWant & (1u << part))) return;
    xMemCopyShort(scratch1k + (uint16_t)part * PART_SIZE, data, len);
    mWant &= ~(1u << part);
}

static void drain(void) {
    CRUMB(0x79);
    while (netQueued()) {
        uint8_t t = netNextQueued(mKey, KEYID_TAG);
#ifndef SEG_UK
        if (t == MSG_PART && !mAuthOnly && netBodyLen >= 8) {
            // echoCtr(4) block(2) part(1) data
            if (rd32(netBody) < mFirstCtr || rd16(netBody + 4) != mBlock) continue;
            takePart(netBody[6], netBody + 7, netBodyLen - 7);
        } else
#endif
        if (t == MSG_BLOCK_WAIT && netBodyLen >= 8) {
            // imageId(4) block(2) waitMs(2), plain: a forged one only makes us listen a little longer (bounded)
            if (rd32(netBody) == mId && rd16(netBody + 4) == mBlock) {
                mWaitMs = rd16(netBody + 6);
                if (mWaitMs < 20) mWaitMs = 20;
                if (mWaitMs > 500) mWaitMs = 500;
            }
        } else if (t == MSG_PART_AUTH && mAuthOnly && netBodyLen >= 16) {
            // imageId(4) block(2) part(1) blockMac(8) data -- trusted only once the whole block's MAC checks out
            if (rd32(netBody) != mId || rd16(netBody + 4) != mBlock) continue;
            if (!mHaveMac) {
                xMemCopy8(mBlockMac, netBody + 7);
                mHaveMac = 1;
            }
            takePart(netBody[6], netBody + 15, netBodyLen - 15);
        }
    }
}

// block MAC check: B0 = imageId | block | len | "OP2BLKMC", then the data zero-padded; first 8 bytes
static bool blockMacOk(void) {
    uint8_t i, diff = 0;
    macAdvance();
    for (i = 0; i < 8; i++) diff |= mX[i] ^ mBlockMac[i];
    return diff == 0;
}

#ifndef SEG_UK
static void writeHeader(uint32_t size, uint8_t type) {
    struct ImgHdr __xdata h;
    h.magic[0] = 'O';
    h.magic[1] = 'P';
    h.magic[2] = '2';
    h.magic[3] = 'I';
    h.id = mId;
    h.size = size;
    h.type = type;
    eepromWrite(IMG_HDR_ADDR, &h, sizeof(h));
}
#endif

struct ImgReq __xdata imgReq;

bool imageFetch(const uint8_t __xdata *key) {
#define id imgReq.id
#define size imgReq.size
#define type imgReq.type
#define flags imgReq.flags
    static uint16_t __xdata nblocks;
    static uint8_t __xdata attempt, i, w;
    static uint32_t __xdata t0, rem, dest;
    static bool __xdata fw;
    CRUMB(0x70);
    t0 = timerGet();
#ifdef SEG_UK  // firmware only, into the internal flash stage (ota.c)
#ifdef SEG_NO_OTA
    return false;  // a build with the log reaches into the stage
#endif
    fw = true;
    if (type != DATATYPE_FW || size == 0 || size > OTA_STAGE_MAX || !(flags & IMG_FLAG_AUTH_ONLY)) return false;
    dest = OTA_STAGE;
    otaStageBegin();
#else
    fw = type == DATATYPE_FW || type == DATATYPE_NFC;  // staged in the OTA region, not shown
    if (size == 0 || size > (type == DATATYPE_NFC ? 2048UL : fw ? FW_MAX_SIZE : 2UL * PLANE_SIZE)) return false;
    if (type != DATATYPE_RAW_1BPP && type != DATATYPE_RAW_2BPP && type != DATATYPE_G5 && !fw) return false;
    powerUp(PWR_EEPROM);
    if (!eepromOk) return false;
    dest = fw ? otaBase() : IMG_DATA_ADDR;
    if (!dest) return false;
#endif
    mId = id;
    mKey = key;
    mAuthOnly = flags & IMG_FLAG_AUTH_ONLY;
    mFirstCtr = netCtr;
    imageRequests = 0;
    imageWaits = 0;
    if (mAuthOnly) {
        static const char __code label[16] = "OEPL2-BLOCK-MAC";
        for (i = 0; i < 16; i++) mKmac[i] = label[i];
        aesBlock(key, mKmac);
    }
    nblocks = (size + 1023) >> 10;
#ifndef SEG_UK  // (internal flash: each 1 KB page is erased as its block is written)
    if (fw) eepromErase(dest, (size + 4095) >> 12);
    else eepromErase(IMG_HDR_ADDR, 1 + ((size + 4095) >> 12));
#endif
    CRUMB(0x77);
    CRUMB_ARG(netQueued());  // more than 16: the free count wrapped (RX bookkeeping race)
    CRUMB(0x72);
    while (netQueued()) netNextQueued(key, KEYID_TAG);
    CRUMB(0x73);
    for (mBlock = 0; mBlock < nblocks; mBlock++) {
        rem = size - ((uint32_t)mBlock << 10);
        mBlockLen = rem > 1024 ? 1024 : (uint16_t)rem;
        mParts = (mBlockLen + PART_SIZE - 1) / PART_SIZE;
        wdtKick();
        CRUMB(0x71);
        for (attempt = 0; attempt < 10; attempt++) {
            if (!attempt || mAuthOnly && !mWant) {
                mWant = (1u << mParts) - 1;
                mHaveMac = 0;
                if (mAuthOnly) macStart();
            }
            CRUMB(0x7D);
            request();
            mWaitMs = 0;
            collect(30);
            drain();
            for (w = 0; mWant && mWaitMs && w < 8; w++) {  // the AP is fetching the block: keep listening
                uint16_t ms = mWaitMs;
                mWaitMs = 0;
                imageWaits++;
                collect(ms);
                drain();
            }
            if (!mWant) {
                if (!mAuthOnly || blockMacOk()) break;
                pr("img: block %u bad MAC, again\n", mBlock);
            }
        }
        if (mWant || attempt == 10) {
            pr("img: block %u failed, missing %04x\n", mBlock, mWant);
            return false;
        }
        CRUMB(0x7B);
#ifdef SEG_UK
        if (!otaStageBlock(mBlock, scratch1k, mBlockLen)) {
            pr("img: block %u not stored\n", mBlock);
            return false;
        }
#else
        eepromWrite(dest + ((uint32_t)mBlock << 10), scratch1k, mBlockLen);
#endif
        CRUMB(0x7C);
    }
    if (fw) {  // nothing to show; the screen keeps its image
        pr("staged: %lu bytes", size);
        pr(" in %lu ms\n", (timerGet() - t0) / TIMER_TICKS_PER_MS);
        return true;
    }
#ifndef SEG_UK
    writeHeader(size, type);
    imageId = id;
    mType = type;
    pr("img: %lu B (%s, %02x) %lu ms, %u req, %u waits\n", size, mAuthOnly ? "auth-only" : "encrypted",
       type, (timerGet() - t0) / TIMER_TICKS_PER_MS, imageRequests, imageWaits);
#endif
    return true;
}
#undef id
#undef size
#undef type
#undef flags

#ifndef SEG_UK
// ---- drawing ----------------------------------------------------------------------------------------------------
// Some panels (EPD_BYTEWISE_CS, e.g. the 2.7" UC) need chip select toggled around every data byte, as OEPL does;
// a stream under one select comes out as garbage on them.
#ifdef EPD_BYTEWISE_CS
#define dataBegin()
#define dataEnd()
#define dataByte(b) \
    do {            \
        epdSelect(); \
        epdSend(b);  \
        epdDeselect(); \
    } while (0)
#else
#define dataBegin() epdSelect()
#define dataEnd() epdDeselect()
#define dataByte(b) epdSend(b)
#endif

static void sendPlane(uint32_t addr) {
    uint16_t c;
    dataBegin();
    for (c = 0; c < PLANE_SIZE; c++) {
        if (c % 512 == 0) {
            dataEnd();
            eepromRead(addr + c, scratch1k, 512);
            dataBegin();
        }
        dataByte(scratch1k[c % 512]);
    }
    dataEnd();
}

// decoder state and one decoded line: awake.g5 (mem.h)

// G5 stream after a 6-byte OEPL header (size, w, h, bpp): SCREEN_HEIGHT lines of black, then (bpp 2) of red.
// Decoded line by line straight to the EPD, refilling a 1 KB window from EEPROM like OEPL's decompressImageG5().
static bool drawG5(void) {
    uint32_t rd = IMG_DATA_ADDR;
    uint16_t y, maxY;
    uint8_t i, bpp;
    uint16_t sum = 0, x = 0;  // checksum of the decoded planes, printed so the coordinator side can compare
    int rc;
    eepromRead(rd, scratch1k, 1024);
    bpp = scratch1k[5] > 0x20 ? scratch1k[5] - 0x20 : scratch1k[5];
    maxY = bpp == 2 ? 2 * SCREEN_HEIGHT : SCREEN_HEIGHT;
    if (g5_decode_init(&awake.g5.dec, SCREEN_WIDTH, maxY, scratch1k + scratch1k[0], 1024) != G5_SUCCESS) return false;
    beginFullscreenImage();
    if (bpp != 2) clearScreen();
    beginWriteFramebuffer(EPD_COLOR_BLACK);
    for (y = 0; y < maxY; y++) {
        if (y == SCREEN_HEIGHT) {
            endWriteFramebuffer();
            beginWriteFramebuffer(EPD_COLOR_RED);
        }
        rc = g5_decode_line(&awake.g5.dec, awake.g5.line);
        if (rc != G5_SUCCESS && rc != G5_DECODE_COMPLETE) {
            pr("g5: decode error %d at line %u\n", rc, y);
            break;
        }
        if ((uint16_t)awake.g5.dec.pBuf > (uint16_t)scratch1k + (1024 - 256)) {
            uint16_t used = (uint16_t)awake.g5.dec.pBuf - (uint16_t)scratch1k;
            rd += used;
            awake.g5.dec.pBuf = scratch1k;
            eepromRead(rd, scratch1k, 1024);
            wdtKick();
        }
        dataBegin();
        for (i = 0; i < SCREEN_WIDTH / 8; i++) {
            dataByte(awake.g5.line[i]);
            sum += awake.g5.line[i];
            x = (x << 1 | x >> 15) ^ awake.g5.line[i];
        }
        dataEnd();
    }
    endWriteFramebuffer();
    pr("g5: %u lines, sum %04x rot %04x\n", y, sum, x);
    return true;
}

static bool drawOnce(void) {
    bool ok;
    powerUp(PWR_EEPROM | PWR_EPD);
    if (!epdOk) {
        powerDown(PWR_EEPROM);
        return false;
    }
    if (mType == DATATYPE_G5) {
        drawG5();
    } else {
        beginFullscreenImage();
        if (mType == DATATYPE_RAW_1BPP) clearScreen();
        beginWriteFramebuffer(EPD_COLOR_BLACK);
        sendPlane(IMG_DATA_ADDR);
        endWriteFramebuffer();
        if (mType == DATATYPE_RAW_2BPP) {
            beginWriteFramebuffer(EPD_COLOR_RED);
            sendPlane(IMG_DATA_ADDR + PLANE_SIZE);
            endWriteFramebuffer();
        }
    }
    if (uiOvlNoSig || uiLowBatt) uiOverlay();
    ok = drawChecked();
    powerDown(PWR_EPD | PWR_EEPROM);
    return ok;
}

void imageDraw(void) {
    uiPairedPending = false;  // an image replaces the pairing code: no "paired" screen any more
    uiImagePending = false;
    CRUMB(0x74);
    if (imageId) uiSession(drawOnce);
    CRUMB(0x75);
}
#endif  // !SEG_UK
