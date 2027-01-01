// OEPL2 tag firmware: pairing (code on screen, join on 15/20/25/26), then encrypted check-ins and image transfer.
// The protocol: the OEPL2_Protocol repository, spec/.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "aes.h"
#include "asmUtil.h"
#include "battery.h"
#include "boardcommon.h"
#include "ccm8.h"
#include "crumb.h"
#include "cpu.h"
#include "eeprom.h"
#include "entropy.h"
#include "i2c.h"
#include "ident.h"
#include "image.h"
#include "ota.h"
#include "net.h"
#include "nfc.h"
#include "power.h"
#include "printf.h"
#include "radio.h"
#include "screens.h"
#include "soc.h"
#include "store.h"
#include "tagtype.h"
#include "timer.h"
#include "uart.h"
#include "ui.h"
#include "wdt.h"
#ifdef SEG_UK
#include "segui.h"
#endif

int8_t adcSampleTemperature(void) __reentrant;

// OEPL1 checks these 8 bytes before applying an OTA image (its firmware magic: 0xdeadd0d0beefcafe + hwType +
// 256 * subtype). Reserved here, blank; the coordinator patches in the value for the target OEPL1 tag when
// migrating it (docs/OEPL1-BRIDGE.md). OEPL2's own OTA ignores them.
static const uint8_t __code __at(0x008b) oepl1Magic[8] = {0, 0, 0, 0, 0, 0, 0, 0};

static const uint8_t __code kChannels[4] = {15, 20, 25, 26};
#ifdef SEG_UK
// the segmented display shows digits only: 15 random digits and a Luhn check digit, on two pages (segui.c)
static const char __code kAlpha[] = "0123456789";
#define ALPHA_N 10
#define ALPHA_LIMIT 250  // random bytes below this give an unbiased digit
#else
static const char __code kAlpha[] = "abcdefghijkmnpqrstuvwxyz";  // 24 letters, no l / o
#define ALPHA_N 24
#define ALPHA_LIMIT 240
#endif

// Luhn mod 24 check letter over the code's letters (catches every single wrong letter and nearly every swap of
// neighbours), so the web UI can reject a mistyped code before anything is sent to a tag. Mod 10 (the usual Luhn
// check digit) on the segmented tag
static uint8_t alphaIndex(char c) {
    uint8_t i;
    for (i = 0; i < ALPHA_N; i++)
        if (kAlpha[i] == c) return i;
    return 0;
}

static char luhnCheck(const char __xdata *s, uint8_t n) {
    uint8_t factor = 2, sum = 0, add;
    while (n--) {
        add = factor * alphaIndex(s[n]);
        factor = factor == 2 ? 1 : 2;
        sum = (sum + add / ALPHA_N + add % ALPHA_N) % ALPHA_N;
    }
    return kAlpha[(ALPHA_N - sum) % ALPHA_N];
}

static char __xdata mCode[CODE_LEN];
static uint8_t __xdata mKp[16];
static uint8_t __xdata mFlags;
static uint16_t __xdata mBattery;
static int8_t __xdata mTemp;
static int8_t __xdata mApRssi;   // the AP's reading of our last frame (from REPLY)
static uint16_t __xdata mInterval;
// check in again at once (an image or command was handled). Was mInterval = 0: a "nothing new" reply keeps the interval,
// so the tag checked in again and again, and when one of those was missed it slept for 0 s, which sleepForMsec() takes
// as ~49 days (tags that never woke after a transfer or an update)
static bool __xdata mNow;
static uint8_t __xdata mCheckins;
#ifdef PS_TEST
#define MAX_INTERVAL 20U  // test build: quick missed rounds
#else
#define MAX_INTERVAL 1800U          // seconds: the longest check-in interval we accept
#define MISS_RETRY_S 30U            // after a missed check-in, the next attempt comes at most this much later
#endif
#ifdef BATT_TEST
#define BATT_PERIOD 60UL  // test build: every minute
#else
#define BATT_PERIOD (4UL * 3600)    // battery + temperature: at boot (and so at the first join), then every 4 h
#endif
static uint32_t __xdata mSinceBatt = BATT_PERIOD;
#define BATT_LOW_NOW (setRec.flags & SET_NIMH ? BATT_LOW_NIMH_MV : BATT_LOW_MV)  // the icon, for the battery type

static bool __xdata mStorage;          // STORAGE received: confirming it, no other command
static uint16_t __xdata mDiagLeft;     // seconds the diagnostics screen still stays (0: not shown)
static uint8_t __xdata mSoon;         // seconds until the next check-in, overriding the interval once (0: none)

// CHECKIN: send only what the AP has not had yet. Events set a P_ bit; the values that change on their own are
// compared with what the last answered check-in carried. Any answer (ACK or REPLY) means the check-in arrived.
static uint8_t __xdata mPend;         // P_ bits still to send
#define P_CAPS 0x01
#define P_WAKE 0x02  // TLV 05: after boot and after a non-timer wake
#define P_BATT 0x04
#define P_FW 0x08
#define P_ALL 0x0F
static uint16_t __xdata mIvalSent, mAckSent;
static uint32_t __xdata mImgSent;
static int8_t __xdata mSigSent, mSigBuilt;  // signal the AP has / the one in the check-in being sent
static bool __xdata mSigIncl;
static bool __xdata mSentValid;       // the shadows above hold what the AP has (false: send everything)
static uint8_t __xdata mResetReason;  // TLV 05: 0 power-on, 1 watchdog/software, 3 low-battery guard
static uint8_t __xdata mLastWake;     // TLV 05: 0 timer, 1 RF, 2 GPIO, 0xFF unknown (boot)
static uint32_t __xdata mRenderDone;  // TLV 06: image id just drawn (0xFFFFFFFF: nothing to report)

static uint8_t wakeCode(uint8_t r) { return (r & 0x08) ? 0 : (r & 0x02) ? 1 : (r & 0x04) ? 2 : 0xFF; }

static uint8_t caps(void) {
    return 0x01 | 0x04 | 0x20 | ((setRec.flags & SET_RF_WAKE) ? 0x08 : 0) | (nfcAddr ? 0x10 : 0);
}

// below BATT_CRITICAL_MV: nothing that can brown out halfway (radio, flash writes); measure again every hour.
// A tag on a dying battery otherwise reboots in a loop, writing an epoch bit each time (and erasing the
// infopage every 3072 boots).
static void batteryGuard(void) {
    uint16_t mv;
    while ((mv = battGaugeMv()) < BATT_CRITICAL_MV) {
        powerUp(PWR_UART);
        pr("battery %u mV: low, sleep 1 h\n", mv);
        mResetReason = 3;
        wdtKick();
        doSleep(3600000UL);
    }
    mBattery = mv;
}

// power-save: no radio at all, a daily redraw with the "sleeping" overlay; only a reboot (power removed) ends it
#ifdef PS_TEST
#define PS_UNPAIRED_S 120UL        // test build: 2 minutes
#define PS_NOAP_S 300UL         // (5 min, so the no-signal icon can be tested first)
#define PS_PERIOD_MS 180000UL      // and a redraw every 3 minutes
#else
#define PS_UNPAIRED_S (24UL * 3600)          // unpaired for a day
#define PS_NOAP_S (7UL * 24 * 3600)          // paired, but no AP found for a week
#define PS_PERIOD_MS (24UL * 3600 * 1000)  // daily redraw against fading / ghosting
#endif
static uint32_t __xdata mWithoutAp;  // seconds since the last successful check-in
#ifdef PS_TEST
#define NOSIG_S 40UL
#else
#define NOSIG_S 1800UL  // the "no signal" icon appears after more than half an hour without an AP
#endif

static void redrawStatus(void) {  // the stored image again, with the current overlay icons
    if (imageId) imageDraw();
}

#ifndef NO_DIAG
// ---- diagnostics screen (command DIAG): plain text, formatted by hand (release builds have no printf)
static char __xdata *__xdata mP;
static void dS(const char __code *s) { while (*s) *mP++ = *s++; }
static void dX(const char __xdata *s) { while (*s) *mP++ = *s++; }
static void dU(uint16_t v) {
    static char __xdata b[6];
    static uint8_t __xdata n;
    n = 0;
    do { b[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) *mP++ = b[--n];
}
static void dI(int16_t v) {
    if (v < 0) { *mP++ = '-'; v = -v; }
    dU(v);
}
static void dH(uint8_t v) {
    *mP++ = "0123456789ABCDEF"[v >> 4];
    *mP++ = "0123456789ABCDEF"[v & 15];
}
static void storageMode(void);  // (used by the command handler above its definition)
static void diagShow(void) {
    static uint8_t __xdata i;
    static uint8_t __xdata k;
    k = 0;  // as many lines as fit are drawn: the name (when it has one) second, after the MAC
    mP = diagText[k++]; dS("MAC "); for (i = 6; i--;) dH(mSelfMac[i]); *mP = 0;
    if (storeName()) { mP = diagText[k++]; dX(storeNameBuf); *mP = 0; }
    mP = diagText[k++]; dS("FW "); dH(FW_VERSION >> 8); dH(FW_VERSION & 0xFF);
    dS(mResetReason == 3 ? " low battery" : mResetReason ? " reboot" : " power-on"); *mP = 0;  // 1: watchdog or software
    mP = diagText[k++]; dS("Batt "); dU(mBattery); dS(" mV "); dI(mTemp); dS(" C"); *mP = 0;
    mP = diagText[k++]; dS("RSSI "); dI(netRssi); dS(", AP "); dI(mApRssi); *mP = 0;
    mP = diagText[k++]; dS("Ch "); dU(netChannel); dS(", AP "); dH(netAp[1]); dH(netAp[0]); *mP = 0;
    mP = diagText[k++]; dS("Every "); dU(mInterval); dS(" s"); *mP = 0;
    while (k < DIAG_LINES) diagText[k++][0] = 0;
    uiShowDiag();
}

static void diagEnd(void) {  // back to the picture (or the paired screen without one)
    if (imageId) imageDraw();
    else uiShowPaired();
}
#endif

#ifdef AWAKE_TEST
static uint32_t __xdata mAwakeT0;
#endif
static void storageMode(void);  // used by the command handler, above its definition (all builds)

static void lostAp(void) {
    if (!uiOvlNoSig && mWithoutAp > NOSIG_S) {
        pr("no AP for %lu s: no-signal icon\n", mWithoutAp);
        uiOvlNoSig = true;
        redrawStatus();
    }
}

static void powerSave(void) {
    pr("ps: no network, sleeping (reboot to continue)\n");
    if (!(setRec.flags & SET_SLEPT)) {  // the way out is a restart: let it know the screen says "sleeping"
        setRec.flags |= SET_SLEPT;
        storeSaveSettings();
    }
    while (1) {
        wdtKick();
        powerUp(PWR_UART);  // doSleep switched it off
        pr("ps: refresh %u", uiSleepWeek);
        mBattery = battGaugeMv();
        pr(", battery %u mV\n", mBattery);
        uiLowBatt = mBattery && mBattery < BATT_LOW_NOW;
        uiOvlNoSig = true;
        uiEpdRetry();  // one display session per day, even after earlier display trouble
        uiShowSleeping();  // white screen with the text and icons: the last image is gone
        pr("ps: drawn (%02x)\n", uiEpdLastFault);
        uiSleepWeek++;
        doSleep(PS_PERIOD_MS);
    }
}

#define CI_BOOT 0x01
#define CI_PAIRED 0x02
#define CI_XFER_FAIL 0x04
#define CI_LOW_BATT 0x08
#define CI_OTA_APPLY 0x10   // firmware received and accepted: applying it after this check-in
#define CI_OTA_REJECT 0x20  // firmware received but refused (not OEPL2, or built for another board)
#define CI_EPD_FAULT 0x40   // the last display session failed (details in TLV 01)
#define CI_EPD_OFF 0x80     // the display kept failing: the tag no longer drives it

#define REPLY_WINDOW_MS 40

static void prMac(const uint8_t __xdata *m) {
    uint8_t i = 8;
    while (i--) pr("%02x", m[i]);
    pr(" \n");
}

static void reboot(void) {
    pr("rebooting\n");
    CRUMB(0xF0);
    timerDelay(TIMER_TICKS_PER_SECOND / 10);
    wdtDeviceReset();
}

// ---- pairing ---------------------------------------------------------------------------------------------------
static void makeCode(void) {
    uint8_t __xdata seed[16], blk[16];
    uint8_t n = 0, i, ctr = 0;
    entropyInit();
    for (i = 0; i < 8; i++) entropyAdd(mSelfMac[i]);
    powerUp(PWR_RADIO);
    radioRxEnable(true, true);
    entropyGather(2048, 1);
    entropyFinish(seed);
    while (n < CODE_DATA) {
        for (i = 0; i < 16; i++) blk[i] = 0;
        blk[0] = ctr++;
        aesBlock(seed, blk);
        for (i = 0; i < 16 && n < CODE_DATA; i++)
            if (blk[i] < ALPHA_LIMIT) mCode[n++] = kAlpha[blk[i] % ALPHA_N];
    }
    for (i = 0; i < 16; i++) seed[i] = blk[i] = 0;
    mCode[CODE_DATA] = luhnCheck(mCode, CODE_DATA);
}

static void deriveKp(void) {
    uint8_t __xdata b[16], x[16];
    uint16_t r;
    uint8_t j;
    for (j = 0; j < CODE_DATA; j++) mKp[j] = mCode[j];  // the check letter adds nothing secret
    mKp[15] = 0;
    xMemCopy8(b, mSelfMac);
    b[8] = 'O'; b[9] = 'E'; b[10] = 'P'; b[11] = 'L'; b[12] = '2'; b[13] = 'K'; b[14] = 'D'; b[15] = 'F';
    for (r = 0; r < 1024; r++) {
        xMemCopyShort(x, b, 16);
        aesSetKey(mKp);
        aesEnc(x);
        for (j = 0; j < 16; j++) mKp[j] ^= x[j];
        if (!(r & 127)) wdtKick();
    }
}

// one JOIN_REQ on the current channel and a short listen. 1 = saw a coordinator (JOIN_WAIT), 2 = paired
static uint8_t joinAttempt(void) {
    uint8_t t;
    uint32_t start = timerGet();
    netSendJoinReq();
    while (!elapsed(start, 30)) {
        t = netReceive(5);
        if (t == MSG_JOIN_WAIT) {
            pr("join: ch %d waits for the code\n", netChannel);
            return 1;
        }
        if (t == MSG_JOIN_ACCEPT) {
            if (!netOpen(mKp, KEYID_PAIR) || netBodyLen < 28) {
                netJoinRejects++;
                pr("join: bad MIC (wrong code?)\n");
                return 1;
            }
            memset(&keyRec, 0, sizeof(keyRec));
            xMemCopyShort(keyRec.key, netBody, 16);
            xMemCopy8(keyRec.coord, netBody + 16);
            keyRec.channel = netBody[24];
            keyRec.interval = rd16(netBody + 25);
            keyRec.epochBase = 0;
            if (!storeSaveKey()) {
                pr("join: key not stored\n");
                return 1;
            }
            pr("join: PAIRED, ch %d, %u s\n", keyRec.channel, keyRec.interval);
            return 2;
        }
    }
    return 0;
}

static void pairingMode(void) {
    uint8_t lockedCh = 0, i, r;
    uint16_t cycles = 0, lockedCycles = 0;
    uint32_t unpairedS = 0;
    if (!storeLoadCode(mCode)) {
        makeCode();
        storeSaveCode(mCode);
    }
    pr("pairing code: ");
    for (i = 0; i < CODE_LEN; i++) {
        if (i && !(i & 3)) pr("-");
        pr("%c", mCode[i]);
    }
    pr("\n");
    deriveKp();
    uiShowCode(mCode);
    while (1) {
        wdtKick();
        powerUp(PWR_UART | PWR_RADIO);
        radioRxEnable(true, true);
        r = 0;
        if (lockedCh) {
            netSetChannel(lockedCh);
            r = joinAttempt();
            if (r != 2 && ++lockedCycles > 200) lockedCh = 0;  // ~10 min without the code being entered
        } else {
            for (i = 0; i < 4 && r == 0; i++) {
                netSetChannel(kChannels[i]);
                r = joinAttempt();
                if (r == 1) {
                    lockedCh = kChannels[i];
                    lockedCycles = 0;
                }
            }
        }
        if (r == 2) break;
        powerDown(PWR_RADIO);
        cycles++;
#ifdef SEG_UK
        // two pages: they alternate while someone may be reading them (the first 10 minutes, and while a coordinator
        // waits for the code: every 6 s), else page 1 stays
        if (lockedCh || cycles < 60) {
            if (!lockedCh || (cycles & 1)) uiCodePage(uiCodePageNow() ^ 1);
        } else if (uiCodePageNow()) {
            uiCodePage(0);
        }
#endif
        {
            uint32_t ms = lockedCh ? 3000UL : cycles < 60 ? 10000UL : cycles < 120 ? 60000UL : 600000UL;
            unpairedS += ms / 1000;
            if (unpairedS >= PS_UNPAIRED_S) powerSave();  // a day without being paired: does not return
            doSleep(ms);
        }
    }
    powerDown(PWR_RADIO);
    mFlags |= CI_PAIRED;  // runMode() finds an AP and confirms the pairing with its first CHECKIN
}

// ---- APs ---------------------------------------------------------------------------------------------------------
extern uint8_t __xdata radioChannel;
static bool __xdata mHaveAp;
static uint16_t __xdata mAckSeq;  // last command we carried out (reported in every CHECKIN)
static uint32_t __xdata mReplyTicks;
static bool __xdata mIdentPending;
static uint32_t __xdata mSinceScan;  // seconds since the last full scan
#define SCAN_PERIOD (24UL * 3600)

static void selectChannel(uint8_t ch) {  // radio may be off: takes effect at the next powerUp(PWR_RADIO)
    netChannel = ch;
    radioChannel = ch;
}

// Ka = AES(Kt, "OEPL2AP" 00 | apMac)
static void deriveKa(const uint8_t __xdata *ap, uint8_t __xdata *out) {
    static const char __code label[8] = "OEPL2AP";
    uint8_t i;
    for (i = 0; i < 8; i++) {
        out[i] = label[i];
        out[8 + i] = ap[i];
    }
    aesBlock(keyRec.key, out);
}

// ---- scan: DISCOVER on every channel, keep the AP with the best round trip --------------------------------------
// Round trip = the weaker of how we hear the AP and how it heard us (AP_HERE carries its reading). The AP's channel
// comes from AP_HERE itself: close by, an AP on a neighbouring channel can bleed over into our scan.
static int8_t __xdata mBestScore;
static uint8_t __xdata mBestCh, mBestAp[8], mBestKa[16];
static bool __xdata mFound;
static int8_t __xdata mApScore;  // round-trip score of the current AP at selection time

static void scanChannel(uint8_t ch) {
    uint8_t __xdata ka[16];
    uint32_t ctr, t;
    selectChannel(ch);
    CRUMB(0x30);
    powerUp(PWR_RADIO);
    radioRxEnable(true, true);
    ctr = netSendDiscover();
    t = timerGet();
    while (!elapsed(t, 60) && netQueued() < 8);
    powerDown(PWR_RADIO);
    CRUMB_ARG(netQueued());
    CRUMB(0x32);
    while (netQueued()) {
        int8_t score;
        CRUMB(0x33);
        if (netTakeQueued() != MSG_AP_HERE) continue;
        CRUMB(0x34);
        deriveKa(netSrc, ka);
        if (!netOpen(ka, KEYID_TAG) || netBodyLen < 7 || rd32(netBody) != ctr) continue;
        score = (int8_t)netBody[5] < netRssi ? (int8_t)netBody[5] : netRssi;
        pr("scan: ch %d", netBody[4]);
        pr(" rssi %d", netRssi);
        pr("/%d\n", (int8_t)netBody[5]);
        if (!mFound || score > mBestScore) {
            mBestScore = score;
            mBestCh = netBody[4];
            xMemCopy8(mBestAp, netSrc);
            xMemCopyShort(mBestKa, ka, 16);
            mFound = true;
        }
    }
}

// full scan; switches AP only when another one is clearly better (3 dB), unless we have none
static bool scan(void) {
    uint8_t i;
    mFound = false;
    for (i = 0; i < 4; i++) scanChannel(kChannels[i]);
    if (!mFound) {
        if (mHaveAp) selectChannel(keyRec.channel);
        return false;
    }
    if (mHaveAp && !memcmp(mBestAp, netAp, 8)) {
        mApScore = mBestScore;
    } else if (!mHaveAp || mBestScore >= mApScore + 3) {
        xMemCopy8(netAp, mBestAp);
        xMemCopyShort(netKa, mBestKa, 16);
        mApScore = mBestScore;
        mIdentPending = true;  // a new AP: tell it (and the coordinator) who we are
        if (keyRec.channel != mBestCh) {
            keyRec.channel = mBestCh;  // remembered for the next boot
            storeSaveKey();
        }
    }
    selectChannel(keyRec.channel);
    pr("ap: ch %d", keyRec.channel);
    pr(", round trip %d dBm\n", mApScore);
    return true;
}

// ---- run mode --------------------------------------------------------------------------------------------------
static uint8_t __xdata mOtaPending;  // 1 accepted, 2 reported: apply

static void doFirmware(uint16_t seq) {
    uint8_t r;
    pr("cmd: firmware, %lu bytes\n", imgReq.size);
    powerUp(PWR_RADIO);
    radioRxEnable(true, true);
    if (!imageFetch(netKa)) {
        powerDown(PWR_RADIO);
        mFlags |= CI_XFER_FAIL;
        mNow = true;
        return;
    }
    powerDown(PWR_RADIO);
    powerUp(PWR_EEPROM);
    r = otaCheck(imgReq.size, imgReq.flags & IMG_FLAG_FORCE);
    powerDown(PWR_EEPROM);
    mAckSeq = seq;  // done either way: never fetch the same image in a loop
    if (r == OTA_OK && (mBattery = battGaugeMv()) < OTA_MIN_MV) {
        // the self-updater rewrites the whole flash with nothing to fall back on: a brown-out halfway needs a programmer
        pr("ota: %u mV < %u: not applied\n", mBattery, OTA_MIN_MV);
        r = OTA_BAD;
    }
    if (r == OTA_OK) {
        mFlags |= CI_OTA_APPLY;
        mOtaPending = 1;
    } else {
        pr(r == OTA_SAME ? "ota: already running this firmware\n" : "ota: image refused (%u)\n", r);
        if (r != OTA_SAME) mFlags |= CI_OTA_REJECT;
    }
    mNow = true;
}

#ifndef SEG_UK  // (no NFC chip on the segmented tag)
static uint8_t __xdata mNfcStatus = 0xFF;  // result of the last NFC write (NFC_*), reported once in TLV 07
static uint16_t __xdata mNfcLen;

static void doNfc(uint16_t seq) {
    pr("cmd: nfc content, %lu bytes\n", imgReq.size);
    powerUp(PWR_RADIO);
    radioRxEnable(true, true);
    if (!imageFetch(netKa)) {
        powerDown(PWR_RADIO);
        mNfcStatus = NFC_XFER;
        mNow = true;
        return;  // not acknowledged: the AP offers it again
    }
    powerDown(PWR_RADIO);
    mNfcLen = imgReq.size;
    mNfcStatus = nfcWrite(otaBase(), mNfcLen);
    mAckSeq = seq;  // done either way (the status says how it went): never fetch it in a loop
    mNow = true;
}
#endif

static void doImage(void) {
    uint16_t seq = rd16(netBody + 6);
    imgReq.id = rd32(netBody + 11);
    imgReq.size = rd32(netBody + 15);
    imgReq.type = netBody[19];
    imgReq.flags = netBody[20];
#ifdef SEG_UK  // firmware only: no pictures or NFC content on the segmented tag (the coordinator sends none)
    if (imgReq.type == DATATYPE_FW) doFirmware(seq);
    else mAckSeq = seq;
    return;
#else
    if (imgReq.type == DATATYPE_FW) {
        doFirmware(seq);
        return;
    }
    if (imgReq.type == DATATYPE_NFC) {
        doNfc(seq);
        return;
    }
    if (imgReq.id == imageId) {  // already on screen (e.g. the confirming check-in was lost)
        mAckSeq = seq;
        return;
    }
    pr("cmd: image %lu", imgReq.id);
    pr(", %lu bytes\n", imgReq.size);
    powerUp(PWR_RADIO);
    radioRxEnable(true, true);
    if (imageFetch(netKa)) {
        powerDown(PWR_RADIO);
        uiEpdRetry();
        if (!(imgReq.flags & IMG_FLAG_NO_DRAW)) imageDraw();
        mRenderDone = imgReq.id;  // reported with TLV 06 in the check-in that follows right away
        mAckSeq = seq;
    } else {
        powerDown(PWR_RADIO);
        mFlags |= CI_XFER_FAIL;
    }
    mNow = true;  // report right away
#endif
}

// ---- check-in body: flags, then only TLVs with something the AP has not had yet (OEPL2_Protocol spec/05-checkin.md)
static uint8_t __xdata *__xdata wp;
static uint8_t __xdata stage[4];
static void put(const uint8_t __xdata *src, uint8_t len) {
    while (len--) *wp++ = *src++;
}
static void tlv(uint8_t type, uint8_t len, const uint8_t __xdata *src) {
    *wp++ = type;
    *wp++ = len;
    put(src, len);
}

static uint8_t buildBody(uint8_t __xdata *b) {
    static int8_t __xdata d;
    wp = b;
    *wp++ = mFlags | (uiEpdLastFault ? CI_EPD_FAULT : 0) | (uiEpdOff ? CI_EPD_OFF : 0) | (uiLowBatt ? CI_LOW_BATT : 0);
    if (uiEpdLastFault) tlv(0x01, 1, &uiEpdLastFault);  // EPD_FAULT_* bits of the last failed display session
    if (!mSentValid || mInterval != mIvalSent) tlv(0x02, 2, (const uint8_t __xdata *)&mInterval);
    if (mPend & P_CAPS) {
        stage[0] = caps();
        tlv(0x04, 1, stage);
    }
    if (mPend & P_WAKE) {
        stage[0] = mLastWake;
        stage[1] = mResetReason;
        tlv(0x05, 2, stage);
    }
    if (mRenderDone != 0xFFFFFFFFUL) tlv(0x06, 4, (const uint8_t __xdata *)&mRenderDone);  // the image now on screen
#ifndef SEG_UK
    if (mNfcStatus != 0xFF) {  // result of the NFC write just done
        stage[0] = mNfcStatus;
        stage[1] = mNfcLen;
        stage[2] = mNfcLen >> 8;
        tlv(0x07, 3, stage);
    }
#endif
    if (mPend & P_BATT) {
        stage[0] = mBattery;
        stage[1] = mBattery >> 8;
        stage[2] = mTemp;
        tlv(0x10, 3, stage);
    }
    d = netRssi - mSigSent;
    mSigIncl = !mSentValid || d >= 3 || d <= -3;  // how we hear the AP: only when it moved by 3 dB
    if (mSigIncl) {
        mSigBuilt = netRssi;
        stage[0] = netRssi;
        stage[1] = netLqi;
        tlv(0x11, 2, stage);
    }
    if (!mSentValid || imageId != mImgSent) tlv(0x12, 4, (const uint8_t __xdata *)&imageId);
    if (mPend & P_FW) {
        stage[0] = FW_VERSION & 0xFF;
        stage[1] = FW_VERSION >> 8;
        tlv(0x13, 2, stage);
    }
    if (!mSentValid || mAckSeq != mAckSent) tlv(0x14, 2, (const uint8_t __xdata *)&mAckSeq);
#ifdef BATT_PROBE
    {
        extern void battProbe(uint8_t __xdata * out);
        *wp++ = 0x03;  // TLV 03: battery-monitor candidates (battprobe.c)
        *wp++ = 23;
        battProbe(wp);
        wp += 23;
    }
#endif
    return wp - b;
}

// a check-in got an answer: the AP has everything it carried
static void checkinArrived(void) {
    if (mSigIncl) mSigSent = mSigBuilt;
    mIvalSent = mInterval;
    mAckSent = mAckSeq;
    mImgSent = imageId;
    mPend = 0;
    mSentValid = true;
}

static uint8_t checkin(void) {  // returns 1 when a reply was processed
    static uint8_t __xdata tok[8];
    uint8_t __xdata body[64];  // up to 49 (+ 25 with BATT_PROBE)
    uint8_t bodyLen;
    uint8_t attempt, got;
    for (attempt = 0; attempt < 3; attempt++) {
        uint32_t ctr, start;
        uint16_t seq;
        uint8_t cmd;
        CRUMB(0x10 + attempt);
        bodyLen = buildBody(body);
        ctr = netSeal(MSG_CHECKIN, netAp, netKa, KEYID_TAG, body, bodyLen);  // crypto with the radio still off
        ccmS0Tail(tok);
        powerUp(PWR_RADIO);
        radioRxEnable(true, true);
        netSendSealed();
        CRUMB(0x15);
        start = timerGet();
        got = 0;
        while (!elapsed(start, REPLY_WINDOW_MS)) {
            uint8_t t = netReceive(2);
            if (t == MSG_REPLY) {
                got = 1;
                break;
            }
            if (t == MSG_ACK && netBodyLen >= 8 && !memcmp(netSrc, netAp, 8) && !memcmp(netBody, tok, 8)) {
                got = 2;
                break;
            }
        }
        mReplyTicks = timerGet() - start;
        powerDown(PWR_RADIO);  // radio off before the (slow) decryption
        CRUMB_ARG(got);
        CRUMB(0x16);
        if (!got) {
            CRUMB_DO(crumbMiss());
            pr("ci: no reply (ctr %lx)\n", ctr);
            continue;
        }
        mRenderDone = 0xFFFFFFFFUL;  // the AP has it (any answer means the check-in arrived)
#ifndef SEG_UK
        mNfcStatus = 0xFF;
#endif
        checkinArrived();
        if (got == 2) {  // authenticated "nothing new": no decryption, same interval
            if (netBodyLen >= 9) mApRssi = netBody[8];
            mFlags = 0;
            return 1;
        }
        if (!netOpen(netKa, KEYID_TAG) || netBodyLen < 11 || rd32(netBody) != ctr) {
            pr("ci: reply did not verify\n");
            continue;
        }
        CRUMB(0x18);
        mFlags = 0;
        mInterval = rd16(netBody + 4);
        if (mInterval < 5) mInterval = 5;
        if (mInterval > MAX_INTERVAL) mInterval = MAX_INTERVAL;  // night hold-off is capped at 30 minutes
        pr("ci: reply in %u.%u ms (attempt %d)\n", (uint16_t)(mReplyTicks / TIMER_TICKS_PER_MS),
           (uint16_t)(mReplyTicks % TIMER_TICKS_PER_MS * 10 / TIMER_TICKS_PER_MS), attempt + 1);
        seq = rd16(netBody + 6);
        mApRssi = netBody[8];
        cmd = netBody[10];
        if (cmd != 1 && seq && seq == mAckSeq) cmd = 0;  // a one-shot command we already carried out
        if (mStorage) cmd = 0;  // storage mode is confirming: nothing else any more
        CRUMB(0x20 + (cmd & 0x0F));
        switch (cmd) {
            case 1:  // IMAGE
                if (netBodyLen >= 21) doImage();
                break;
            case 2:  // UNPAIR
                pr("cmd: unpair\n");
                storeForget();
                reboot();
                break;
            case 3:
                if (uiPairedPending) uiShowPaired();  // the first answer after pairing: don't restart with the old code on screen
                reboot();
                break;
            case 4:  // CHANNEL
                if (netBodyLen >= 12 && netBody[11] >= 11 && netBody[11] <= 26) {
                    keyRec.channel = netBody[11];
                    storeSaveKey();
                    selectChannel(keyRec.channel);
                    mHaveAp = false;
                }
                mAckSeq = seq;
                break;
            case 5:  // USE_AP(mac, channel): move to another AP of this network
                if (netBodyLen >= 20) {
                    xMemCopy8(netAp, netBody + 11);
                    deriveKa(netAp, netKa);
                    keyRec.channel = netBody[19];
                    selectChannel(keyRec.channel);
                    mIdentPending = true;
                    pr("cmd: use AP\n");
                }
                mAckSeq = seq;
                mSoon = 5;
                break;
            case 6:  // IDENTIFY: send the identify packet again
                mIdentPending = true;
                mAckSeq = seq;
                mSoon = 5;
                break;
            case 7:  // SCAN: look for a better AP now
                mSinceScan = SCAN_PERIOD;
                mAckSeq = seq;
                mSoon = 5;
                break;
            case 8:  // SET_MAC(mac): store the override, reboot with it (the key stays)
                if (netBodyLen >= 19) {
                    uint8_t i, all0 = 0, allF = 0xFF;
                    for (i = 0; i < 8; i++) {
                        all0 |= netBody[11 + i];
                        allF &= netBody[11 + i];
                    }
                    if (all0 && allF != 0xFF) {
                        xMemCopy8(setRec.mac, netBody + 11);
                        pr("cmd: new MAC, rebooting\n");
                        if (storeSaveSettings()) {
                            if (uiPairedPending) uiShowPaired();  // as for REBOOT
                            reboot();
                        }
                    }
                }
                mAckSeq = seq;
                mSoon = 5;
                break;
            case 9:  // RF_WAKE(on)
                if (netBodyLen >= 12) {
                    uint8_t f = netBody[11] ? (setRec.flags | SET_RF_WAKE) : (setRec.flags & ~SET_RF_WAKE);
                    if (f != setRec.flags) {
                        setRec.flags = f;
                        storeSaveSettings();
                    }
                    rfWakeOn = (f & SET_RF_WAKE) != 0;
                    mPend |= P_CAPS;
                    pr("cmd: RF wake %s\n", rfWakeOn ? "on" : "off");
                }
                mAckSeq = seq;
                mSoon = 5;
                break;
#ifndef NO_DIAG
            case 15:  // DIAG [seconds(2)]: the diagnostics screen for that long (0 or none: about a minute)
                mDiagLeft = netBodyLen >= 13 ? netBody[11] | (uint16_t)netBody[12] << 8 : 0;
                if (!mDiagLeft) mDiagLeft = 60;
                pr("cmd: diagnostics for %u s\n", mDiagLeft);
                mAckSeq = seq;
                diagShow();
                mSoon = 5;
                break;
#endif
            case 20:  // BATTERY(type): 0 primary cells, 1 NiMH (SET_NIMH in the settings, kept on unpair); measured now
                if (netBodyLen >= 12 && netBody[11] < 2) {
                    setRec.flags = (setRec.flags & ~SET_NIMH) | (netBody[11] ? SET_NIMH : 0);
                    storeSaveSettings();
                    mSinceBatt = BATT_PERIOD;
                }
                mAckSeq = seq;
                mSoon = 5;
                break;
#ifndef NO_DIAG
            case 18:  // NAME(name): 0-19 printable ASCII (NAME_MAX), empty clears it; anything else is ignored
                if (netBodyLen <= 11 + NAME_MAX) {
                    static uint8_t __xdata i, len;
                    len = netBodyLen - 11;
                    for (i = 0; i < len && netBody[11 + i] >= 0x20 && netBody[11 + i] < 0x7F; i++)
                        ;
                    if (i == len) {
                        for (i = 0; i < NAME_MAX; i++) setRec.name[i] = i < len ? netBody[11 + i] : 0xFF;
                        if (storeSaveSettings()) {
                            storeName();
                            pr("cmd: name '%s'\n", storeNameBuf);
                            if (!imageId && !mDiagLeft) uiShowPaired();  // the status screen with it
                        }
                    }
                }
                mAckSeq = seq;
                mSoon = 5;
                break;
#endif
#ifdef SEG_UK
            case 19:  // SEGMENTS(id(4) digits(10) icons(2)): what the segmented display shows (segui.c)
                if (netBodyLen >= 11 + 4 + SEG_DIGITS + 2) {
                    uint8_t i;
                    imageId = rd32(netBody + 11);
                    for (i = 0; i < SEG_DIGITS; i++) segDigits[i] = netBody[15 + i] & 0x7F;
                    segIcons = (netBody[15 + SEG_DIGITS] | (uint16_t)netBody[16 + SEG_DIGITS] << 8) & ((1u << SEG_ICONS) - 1);
                    pr("cmd: segments %lu\n", imageId);
                    segShow();
                    if (segShowOk()) mRenderDone = imageId;  // TLV 06 in the check-in that follows right away
                }
                mAckSeq = seq;
                mNow = true;
                break;
#endif
            case 13:  // STORAGE: does not return
                mAckSeq = seq;
                storageMode();
                break;
            case 10:  // REDRAW(icons): the stored image again; icons bit0 no-signal, bit1 low battery, drawn in
                      // addition to the ones the tag shows anyway. 0: as normal (also clears a test redraw)
                if (netBodyLen >= 12) {
                    bool ns = uiOvlNoSig, lb = uiLowBatt;
                    uiOvlNoSig |= (netBody[11] & 1) != 0;
                    uiLowBatt |= (netBody[11] & 2) != 0;
                    pr("cmd: redraw, icons %02x\n", netBody[11]);
                    redrawStatus();
                    uiOvlNoSig = ns;
                    uiLowBatt = lb;
                }
                mAckSeq = seq;
                mSoon = 5;
                break;
        }
        return 1;
    }
    return 0;
}

// STORAGE (OEPL2_Protocol spec/06 "Storage mode"): confirm, forget the pairing, two clearing refreshes to white, then
// sleep until the battery comes out. A tag being stored without a battery keeps a blank screen (no burn-in).
static uint8_t checkin(void);
static void storageMode(void) {
    uint8_t i;
    pr("cmd: storage mode\n");
    mSoon = 0;
    mStorage = true;
    for (i = 0; i < 3; i++) {  // the acknowledgement first: with the key gone we can no longer send it
        if (checkin()) break;  // (the AP may hand us STORAGE again: same cmdSeq, skipped as done)
        wdtKick();
        doSleep(1000);
    }
    pr("storage: unpairing\n");
#ifndef NO_DIAG
    if (setRec.name[0] != (char)0xFF) {  // storage mode clears the tag's name too (spec/06)
        memset(setRec.name, 0xFF, NAME_MAX);
        storeSaveSettings();
    }
#endif
    if (setRec.flags & SET_NIMH) {  // and the battery type (spec/06)
        setRec.flags &= ~SET_NIMH;
        storeSaveSettings();
    }
    storeForget();
    imageForget();
    rfWakeOn = false;
    uiEpdRetry();
    for (i = 0; i < 2; i++) {  // the ZBS243 drivers have one refresh: the full one
        wdtKick();
        uiShowBlank();
    }
    pr("storage: blank, off until power-off\n");
    while (1) {  // radio off, no wake source but the sleep timer: wake, pet, sleep again
        wdtKick();
        doSleep(0);  // sleepForMsec(0) = the longest it has (0xFFFFFFFF ms, ~49 days)
    }
}

static void runMode(void) {
    uint8_t misses = 0, noAp = 0;
    bool low;
    selectChannel(keyRec.channel);
    mInterval = keyRec.interval ? keyRec.interval : 30;
    powerUp(PWR_EEPROM);
    imageInit();
    identEepromSize = eepromGetSize();
    powerDown(PWR_EEPROM);
    // "paired" is drawn after the first check-in that reached the coordinator: after a pairing, and also after a boot
    // of a paired tag without an image (a power cut before it was drawn left the used code on screen; a firmware
    // update left "Updating...")
#ifdef SEG_UK
    // no content survives a restart in RAM, but the panel still shows it: nothing is drawn until the coordinator
    // sends it again (it does after a boot); "paired" only after a pairing
    if (mFlags & CI_PAIRED) uiPairedPending = true;
#else
    if ((mFlags & CI_PAIRED) || !imageId) uiPairedPending = true;
#endif
    // a restart forgets what was drawn over the image (the no-signal and battery icons, power-save's "sleeping"):
    // redraw the stored image once the coordinator has the first check-in (one refresh per boot)
    else uiImagePending = true;
    if (setRec.flags & SET_SLEPT) {  // kept for tags coming from 0020: the flag is cleared, the redraw is above
        setRec.flags &= ~SET_SLEPT;
        storeSaveSettings();
    }
    while (1) {
        wdtKick();
        CRUMB(0x01);
        CRUMB_DO(crumbLoop());
        powerUp(PWR_UART);
#ifdef RFWAKE_DEBUG
        pr("rfdbg loop: wake %02x\n", wakeReason);
        {
            extern void rfDebugWoke(void);
            rfDebugWoke();
        }
#endif
        if (!mHaveAp || mSinceScan >= SCAN_PERIOD) {
            bool had = mHaveAp;
            CRUMB(0x02);
            CRUMB_DO(crumbScan());
            mHaveAp = scan() || had;
            CRUMB(0x03);
            mSinceScan = 0;
            if (!mHaveAp) {
                // no AP of our network anywhere: back off (1, 5, then 10 minutes)
                noAp++;
                {
                    uint32_t ms = noAp < 5 ? 60000UL : noAp < 10 ? 300000UL : 600000UL;
                    mWithoutAp += ms / 1000;
                    if (mWithoutAp >= PS_NOAP_S) powerSave();  // does not return
                    lostAp();
                    doSleep(ms);
                }
                continue;
            }
            noAp = 0;
        }
        if (mSinceBatt >= BATT_PERIOD) {  // SoC gauge, radio off
            mSinceBatt = 0;
            CRUMB(0x04);
            mBattery = battGaugeMv();
            if (mBattery < BATT_CRITICAL_MV) {
                batteryGuard();  // returns once the battery has recovered
                mSinceBatt = BATT_PERIOD;
                continue;
            }
            mTemp = adcSampleTemperature();
            pr("battery %u mV, %d C\n", mBattery, mTemp);
            mPend |= P_BATT;
            low = mBattery < BATT_LOW_NOW;
            if (low) mFlags |= CI_LOW_BATT;
            if (low != uiLowBatt) {  // battery icon on or off
                uiLowBatt = low;
                redrawStatus();
            }
        }
        if (mIdentPending) {
            CRUMB(0x07);
            if (identSend()) mIdentPending = false;
        }
        if (checkin()) {
            CRUMB(0x08);
            misses = 0;
            mWithoutAp = 0;
            if (uiPairedPending) uiShowPaired();  // the coordinator knows now: the code can go
            if (uiImagePending) {
                CRUMB(0x09);
                imageDraw();
            }      // back from power-save: the stored image instead of "sleeping"
            if (uiOvlNoSig) {  // the AP is back: the image without the icon
                uiOvlNoSig = false;
                redrawStatus();
            }
            // firmware arrived during this check-in's command: report it with the next (immediate) check-in, then apply
            if (mOtaPending == 2) {
                CRUMB(0xF4);
                otaApply();
            }  // does not return
            if (mOtaPending) mOtaPending = 2;
            if (mNow) {  // an image arrived / a command was handled: check in again now
                mNow = false;
                continue;
            }
        } else if (++misses >= 3) {
            mHaveAp = false;  // look for an AP again
            misses = 0;
            continue;
        }
        {
            uint16_t s = mSoon ? mSoon : mInterval;  // 5 s after a command, else the interval
            mSoon = 0;
            mNow = false;     // that check-in was missed: the usual retry below
            if (s < 5) s = 5;  // never doSleep(0): that is ~49 days
            // a missed check-in: try again soon, whatever the interval. With 30 minutes a lost AP would otherwise
            // take 3 x 30 minutes to notice; the interval itself is kept and applies again once an AP answers
            if (misses && s > MISS_RETRY_S) s = MISS_RETRY_S;
#ifndef NO_DIAG
            if (mDiagLeft && s > mDiagLeft) s = mDiagLeft;  // wake when the diagnostics screen should end
#endif
            mSinceScan += s;
            mSinceBatt += s;
            if (misses) {
                mWithoutAp += s;
                lostAp();
            }
            CRUMB(0x0B);
            CRUMB_DO(crumbSlept(s));
#ifdef AWAKE_TEST  // test build: how long the tag was awake since the last wake (timer ticks run only while awake)
            pr("awake %lu us\n", (timerGet() - mAwakeT0) * 1000UL / TIMER_TICKS_PER_MS);
#endif
            doSleep((uint32_t)s * 1000UL);
#ifdef AWAKE_TEST
            mAwakeT0 = timerGet();
#endif
            CRUMB(0x0C);
#ifndef NO_DIAG
            if (mDiagLeft) {
                mDiagLeft = mDiagLeft > s ? mDiagLeft - s : 0;
                if (!mDiagLeft) diagEnd();
            }
#endif
        }
        mLastWake = wakeCode(wakeReason);
        if (mLastWake) mPend |= P_WAKE;
        if (mLastWake) {  // woken by something else than the timer (RF wake): check in 5 s later
            powerUp(PWR_UART);  // doSleep() left it off: printing without it hung the tag (watchdog reset)
            pr("wake %02x: check-in in 5 s\n", wakeReason);
            doSleep(5000UL);
        }
    }
}

void main(void) {
    uint16_t epoch;
    setupPortsInitial();
    powerUp(PWR_BASE | PWR_UART);
    timerDelay(TIMER_TICKS_PER_SECOND / 4);
    // read the MAC only after the settle delay: read straight after a flash + reset it came back blank (all FF)
    {
        uint8_t tries, i, blank;
        for (tries = 0; tries < 4; tries++) {
            boardGetOwnMac(mSelfMac);
            blank = 0xFF;
            for (i = 0; i < 8; i++) blank &= mSelfMac[i];
            if (blank != 0xFF) break;
            timerDelay(TIMER_TICKS_PER_MS * 100);
        }
        if (blank == 0xFF) {  // never run (or touch the infopage) without our identity
            pr("\nMAC blank, reboot in 10 s\n");
            CRUMB(0xF3);
            doSleep(10000UL);
            wdtDeviceReset();
        }
    }
    mResetReason = (RESET & 0x01) ? 1 : 0;
#ifdef CRUMBS
    pr("\nboot: reset reason %u\n", mResetReason);
    crumbBoot();
#endif
#ifdef RFWAKE_DEBUG
    pr("rfdbg boot: RESET %02x, wake reason %02x\n", RESET, RADIO_Wake_Reason);
#endif
    mLastWake = 0xFF;
    mRenderDone = 0xFFFFFFFFUL;
    batteryGuard();  // before anything writes flash
    storeCheck();
    storeLoadSettings();
    {
        uint8_t i, all0 = 0, allF = 0xFF;
        for (i = 0; i < 8; i++) {
            all0 |= setRec.mac[i];
            allF &= setRec.mac[i];
        }
        if (all0 && allF != 0xFF) {
            pr("\nfactory MAC ");
            prMac(mSelfMac);
            xMemCopy8(mSelfMac, setRec.mac);
        }
    }
    rfWakeOn = (setRec.flags & SET_RF_WAKE) != 0;
#ifdef RFWAKE_TEST
    rfWakeOn = true;  // test build: RF wake on regardless of the setting
#endif
    epoch = storeBootEpoch();
    if (epoch == EPOCH_USED_UP) {  // spec/02 "Tag counters": never wrap, drop the key and pair again
        pr("epoch used up: key forgotten\n");
        storeForget();
        epoch = storeBootEpoch();
    }
    while (epoch >= EPOCH_USED_UP) {  // nothing stored: no counter is safe, so send nothing; retry hourly
        powerUp(PWR_UART);
        pr("store: epoch not stored, sleep 1 h\n");
        wdtKick();
        doSleep(3600000UL);
        CRUMB(0xF1);
        wdtDeviceReset();
    }
    netCtr = (uint32_t)epoch << 16;
    pr("\nOEPL2 tag fw %04x, epoch %u, mac ", FW_VERSION, epoch);
    prMac(mSelfMac);
    mFlags = CI_BOOT;
    mPend = P_ALL;  // everything once after boot
    epdSleepAtBoot();
    nfcDetect();
#ifdef EPD_TIMING
    {
        extern void epdTiming(void);
        epdTiming();
    }
#endif
    if (!storeLoad())
        pairingMode();
    else
        pr("paired, network channel %d\n", keyRec.channel);
    runMode();
}
