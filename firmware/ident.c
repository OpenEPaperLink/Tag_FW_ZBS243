#include "store.h"
#include "battery.h"
#include "ident.h"
#include "mem.h"
#include "crumb.h"
#include "nfc.h"
#ifdef SEG_UK
#include "segdisp.h"
#include "ota.h"
#endif
#ifdef NO_DIAG
#define DIAG_FEAT 0
#else
#define DIAG_FEAT ((1 << 11) | (1 << 13))  // 11: DIAG, 13: NAME (both left out of the log builds: no room)
#endif

#include "asmUtil.h"
#include "g5dec.h"
#include "net.h"
#include "oepl-definitions.h"
#include "power.h"
#include "printf.h"
#include "radio.h"
#include "tagtype.h"
#include "timer.h"

// TLV 09 (OTA URL) only when a build sets one: make OTA_URL='"https://..."' (release.sh sets the release page).

#define PART_DATA 80

uint32_t __xdata identEepromSize;
// the identify TLVs are built in awake.identBlob (mem.h): build() and the sending are both inside identSend()
static uint8_t __xdata mLen;

static void tlvStart(uint8_t t, uint8_t l) {
    awake.identBlob[mLen++] = t;
    awake.identBlob[mLen++] = l;
}
static void put8(uint8_t v) { awake.identBlob[mLen++] = v; }
static void put16(uint16_t v) {
    awake.identBlob[mLen++] = v;
    awake.identBlob[mLen++] = v >> 8;
}
static void putStr(uint8_t t, const char __code *s) {
    uint8_t n = 0;
    while (s[n] && n < 100) n++;
    tlvStart(t, n);
    while (n--) awake.identBlob[mLen++] = *s++;
}

// TLV 19 battery types (spec/07): the one in use, the entry length, then per type: type, capacity in mAh (0: not
// known, the builds don't know the cells), the icon's threshold, no firmware updates, the guard (no radio). This
// firmware measures all three at rest (battery.h). As bytes: SDCC makes each put16() call cost more than its data
#define LE(v) ((v) & 0xFF), ((v) >> 8)
#define BATT_TYPES_BYTES 9, 0, 0, 0, LE(BATT_LOW_MV), LE(OTA_MIN_MV), LE(BATT_CRITICAL_MV), \
                         1, 0, 0, LE(BATT_LOW_NIMH_MV), LE(OTA_MIN_MV), LE(BATT_CRITICAL_MV)
#define BATT_TYPES_LEN 19  // entryLen and two entries of 9
#ifndef SEG_UK  // (it has its TLV 19 in kSegDesc: every byte counts twice there)
static const uint8_t __code kBattTypes[] = {BATT_TYPES_BYTES};
_Static_assert(sizeof(kBattTypes) == BATT_TYPES_LEN, "kBattTypes: BATT_TYPES_LEN is wrong");
static void putCode(const uint8_t __code *p, uint8_t n) {
    while (n--) put8(*p++);
}
static void battTypes(void) {
    tlvStart(0x19, 1 + sizeof(kBattTypes));
    put8(setRec.flags & SET_NIMH ? 1 : 0);  // the type in use
    putCode(kBattTypes, sizeof(kBattTypes));
}
#endif

#ifdef SEG_UK
// TLV 17 SEGMENTS: the segmented display, for command SEGMENTS (19). `version digits icons groups`, then per group
// `first count kind dotIcon dotAfter oneIcon` (kind 0 large, 1 small, 2 smallest; dotIcon: the icon that is this
// group's decimal point, shown after digit dotAfter of the group; oneIcon: a "1" in front of the group; FF none),
// then the icon names, comma-separated. Segment bits per digit: bit0..6 = a..g
#define SEG_DESC_LEN 105  // TLV 17's length (checked below)
static const uint8_t __code kSegDesc[] = {
    0x17, SEG_DESC_LEN,
    1, SEG_DIGITS, SEG_ICONS, 3,
    0, 4, 0, SEGI_L_DOT, 1, SEGI_L_ONE,
    6, 4, 1, SEGI_S_DOT, 1, SEGI_S_ONE,
    4, 2, 2, 0xFF, 0xFF, 0xFF,
    'b', 'g', ',', 'l', 'p', 'o', 'u', 'n', 'd', ',', 'l', 'o', 'n', 'e', ',', 'l', 'd', 'o', 't', ',', 'l', 'p', 'e',
    'n', 'c', 'e', ',', 's', 'p', 'o', 'u', 'n', 'd', ',', 's', 'o', 'n', 'e', ',', 's', 'd', 'o', 't', ',', 's', 'p',
    'e', 'n', 'c', 'e', ',', 'd', 'i', 'a', 'm', 'o', 'n', 'd', ',', 'a', 'r', 'r', 'o', 'w', ',', 's', 't', 'a', 'r',
    ',', 'c', 'i', 'r', 'c', 'l', 'e', ',', 's', 'q', 'u', 'a', 'r', 'e',
    // what it uses (measured, release build at 3.0 V: docs/boards.md): TLV 12 asleep 1.5 uA, a check-in 313 uC;
    // TLV 1A: new content 14.9 mC with its check-in, so the refresh 14.6 mC (no pictures: nothing per KB or image)
    0x12, 3, 15, LE(3130),
    0x1A, 8, 0, 0, 0, 0, 1, 0, LE(146),
    0x19, 1 + BATT_TYPES_LEN, 0, BATT_TYPES_BYTES};  // TLV 19 with type 0 in use (build() changes it for NiMH)
// the table is TLV 17 (2 + SEG_DESC_LEN), TLV 12 (5), TLV 1A (10), TLV 19 (3 + BATT_TYPES_LEN)
_Static_assert(sizeof(kSegDesc) == 2 + SEG_DESC_LEN + 5 + 10 + 3 + BATT_TYPES_LEN, "kSegDesc: a TLV length is wrong");

static void build(void) {
    uint8_t i;
    mLen = 0;
    tlvStart(0x01, 1);
    put8(HW_TYPE);
    tlvStart(0x02, 2);
    put16(FW_VERSION);
    putStr(0x08, "oepl2-zbs243-" HW_STRING);
#ifdef OTA_URL
    putStr(0x09, OTA_URL);
#endif
    // features: 4 temperature, 5 battery sense, 9 STORAGE, 14 SEGMENTS. No pictures or NFC (no external flash);
    // firmware updates staged in internal flash (TLV 18)
    tlvStart(0x0A, 2);
    put16((1 << 4) | (1 << 5) | (1 << 9) | (1 << 14));
    putStr(0x0B, HW_STRING);
#ifndef SEG_NO_OTA
    tlvStart(0x18, 4);  // FW_MAX: the largest firmware image it takes (staged in internal flash, ota.h)
    put16(OTA_STAGE_MAX & 0xFFFF);
    put16(OTA_STAGE_MAX >> 16);
#endif
    for (i = 0; i < sizeof(kSegDesc); i++) put8(kSegDesc[i]);  // TLV 17, 12, 1A, 19
    if (setRec.flags & SET_NIMH) awake.identBlob[mLen - BATT_TYPES_LEN - 1] = 1;  // TLV 19's type in use
}
#else
static void build(void) {
    mLen = 0;
    tlvStart(0x01, 1);  // OEPL hw type
    put8(HW_TYPE);
    tlvStart(0x02, 2);  // firmware version
    put16(FW_VERSION);
#if SCREEN_WIDTH < SCREEN_HEIGHT  // portrait-native buffer (2.9", 2.7"): landscape picture, one quarter turn
    tlvStart(0x03, 4);  // picture size as the user sees it
    put16(SCREEN_HEIGHT);
    put16(SCREEN_WIDTH);
    tlvStart(0x04, 4);  // buffer layout: quarter turns into the buffer, MSB first, 2 planes (black, red), 1 = ink
    put8(1);
#else
    tlvStart(0x03, 4);
    put16(SCREEN_WIDTH);
    put16(SCREEN_HEIGHT);
    tlvStart(0x04, 4);
    put8(0);
#endif
    put8(0);
    put8(2);
    put8(1);
    tlvStart(0x05, 1 + 9);  // colours, in plane-index order
    put8(3);
    put8(255); put8(255); put8(255);
    put8(0); put8(0); put8(0);
#ifdef ACCENT_YELLOW  // BWY panel (make ACCENT=yellow)
    put8(255); put8(255); put8(0);
#else
    put8(255); put8(0); put8(0);
#endif
    tlvStart(0x06, 2);      // image formats: bit0 raw 1bpp, bit1 raw 2bpp, bit2 G5
    put16(0x0007);
    tlvStart(0x07, 5);      // transfer: max blockShift, max part, burst, min gapQ, RX buffers
    put8(10);
    put8(80);
    put8(13);
    put8(0);
    put8(16);
    putStr(0x08, "oepl2-zbs243-" HW_STRING);  // OTA image type
#ifdef OTA_URL
    putStr(0x09, OTA_URL);  // where the coordinator should look for new firmware (only when a build sets one)
#endif
    // features: bit1 NFC, bit4 temperature, bit5 battery sense, bit6 REDRAW, bit7 NFC writing. Every M2 board has the
    // NFC footprint (NFC_TYPE), but only some carry the chip: the NFC bits follow the chip found at boot
    tlvStart(0x0A, 2);
    put16((1 << 4) | (1 << 5) | (1 << 6) | (1 << 9) | DIAG_FEAT | (nfcAddr ? (1 << 1) | (1 << 7) : 0));  // 9: STORAGE
    putStr(0x0B, HW_STRING);
#ifndef NO_DIAG
    {  // TLV 16 NAME: the most it keeps, then its name (encrypted, as all of identify)
        uint8_t n = storeName(), i;
        tlvStart(0x16, 1 + n);
        put8(NAME_MAX);
        for (i = 0; i < n; i++) put8(storeNameBuf[i]);
    }
#endif
    // G5: most colour changes one line may have (the decoder stops at G5_MAX_LINE_FLIPS stored flips; 2 of margin
    // for the end-of-line codes). The coordinator sends busier images raw
    tlvStart(0x0E, 2);
    put16(G5_MAX_LINE_FLIPS - 2);
    if (nfcAddr) {  // NFC chip: I2C address, how it was found, block 0 (serial, lock bytes, capability container)
        uint8_t i;
        tlvStart(0x0D, nfcBlock0Ok ? 18 : 2);
        put8(nfcAddr);
        put8(nfcHow);
        if (nfcBlock0Ok)
            for (i = 0; i < 16; i++) put8(nfcBlock0[i]);
    }
    if (identEepromSize) {
        tlvStart(0x0C, 4);
        put16(identEepromSize);
        put16(identEepromSize >> 16);
    }
    battTypes();
}
#endif

// Sending: round 1 sends every part; each later round sends the parts the AP's ASSOC_ACK did not list, plus the last
// part when no ASSOC_ACK came (the AP answers only after the last part, or when a part completes its set).
// Any ASSOC_ACK echoing a counter of this identify counts, and the masks add up. The AP keeps a set it could not
// complete: when the first part of an identify was lost, the next round's first part completes that set and the AP
// acknowledges it with that part's counter, while the last part, resent with it, started a new set that the AP
// reports as incomplete. A tag that took only the echo of its last part (fw <= 0021) never saw its identify
// acknowledged, sent it again at every check-in, and the AP kept starting a new set: the identify loop.
bool identSend(void) {
    static uint8_t __xdata body[2 + PART_DATA];
    static uint8_t __xdata total, round, i, have, all;
    static bool __xdata acked;
    static uint32_t __xdata ctr, first, echo, start;
    have = 0;
    acked = false;
    CRUMB(0x60);
    build();
    total = (mLen + PART_DATA - 1) / PART_DATA;
    all = (1 << total) - 1;
    powerUp(PWR_RADIO);
    radioRxEnable(true, true);
    first = netCtr;  // every part of this identify carries a counter from here on
    for (round = 0; round < 3 && have != all; round++) {
        for (i = 0; i < total; i++) {
            uint8_t n = i == total - 1 ? mLen - i * PART_DATA : PART_DATA;
            if ((have & (1 << i)) && (acked || i != total - 1)) continue;
#ifdef IDENT_DROP0  // test build: the first part of every identify "lost" in its first round
            if (!round && !i) continue;
#endif
            body[0] = i;
            body[1] = total;
            xMemCopyShort(body + 2, awake.identBlob + i * PART_DATA, n);
            ctr = netSeal(MSG_ASSOC, netAp, netKa, KEYID_TAG, body, 2 + n);
            netSendSealed();
        }
        CRUMB(0x61);
        acked = false;
        start = timerGet();
        while (!elapsed(start, 40)) {
            if (netReceive(2) != MSG_ASSOC_ACK) continue;
            CRUMB(0x62);
            if (!netOpen(netKa, KEYID_TAG) || netBodyLen < 5) continue;
            echo = rd32(netBody);
            if (echo < first || echo > ctr) continue;  // not about this identify
            have |= netBody[4];
            acked = true;
            if (have == all) break;
        }
    }
    powerDown(PWR_RADIO);
    CRUMB_ARG(have);
    CRUMB(0x63);
    pr("ident: %u bytes", mLen);
    pr(have == all ? ", acknowledged" : ", NOT acknowledged");
    pr(" in %u rounds\n", round);
    return have == all;
}
