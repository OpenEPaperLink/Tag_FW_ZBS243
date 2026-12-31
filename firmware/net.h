#ifndef _NET_H_
#define _NET_H_
// OEPL2 frames (OEPL2_Protocol spec/03-radio.md): building, sending, receiving, AES-CCM sealing/opening.
#include <stdbool.h>
#include <stdint.h>

#define OEPL2_PAN 0x4F32
#define MSG_JOIN_REQ 0x01
#define MSG_JOIN_WAIT 0x02
#define MSG_DISCOVER 0x03
#define MSG_PART_AUTH 0x05  // plain image part, authenticated per 1 KB block (OEPL2_Protocol spec/08-images.md)
#define MSG_JOIN_ACCEPT 0x41
#define MSG_AP_HERE 0x42
#define MSG_CHECKIN 0x57  // flags + only what the AP has not had yet (OEPL2_Protocol spec/05-checkin.md); 0x51 (fw < 001B) is retired
#define MSG_REPLY 0x52
#define MSG_BLOCK_WAIT 0x07  // AP -> tag, plain: imageId(4) block(2) waitMs(2): the burst follows when the AP has it
#define MSG_ACK 0x06  // AP -> tag, plain: token(8) apRssi: "nothing new" (token = CHECKIN's S0[8..15])
#define MSG_BLOCK_REQ 0x53
#define MSG_PART 0x54
#define MSG_ASSOC 0x55
#define MSG_ASSOC_ACK 0x56

#define KEYID_PAIR 1
#define KEYID_TAG 2  // = Ka, the per (tag, AP) key

#ifndef FW_VERSION
#define FW_VERSION 0x0028  // override for OTA tests: make EXTRA=-DFW_VERSION=0x0012
#endif

extern uint32_t __xdata netCtr;        // next counter for secured frames we send
extern uint8_t __xdata netBody[100];   // plaintext body of the last opened / received frame
extern uint8_t __xdata netBodyLen;
extern uint8_t __xdata netSrc[8];      // sender of the last received frame
extern uint8_t __xdata netType;
extern int8_t __xdata netRssi;
extern uint8_t __xdata netLqi;
extern uint8_t __xdata netChannel;
extern uint8_t __xdata netAp[8];
extern uint8_t __xdata netKa[16];
extern uint8_t __xdata netJoinRejects;  // accepts that failed verification (wrong code), reported in JOIN_REQ

void netSetChannel(uint8_t ch);
bool netSendJoinReq(void);
// seal into the TX buffer without touching the radio (so the crypto runs with the radio off), then send it
uint32_t netSeal(uint8_t type, const uint8_t __xdata *dst, const uint8_t __xdata *key, uint8_t keyId,
                 const uint8_t __xdata *body, uint8_t len);
bool netSendSealed(void);
uint32_t netSendDiscover(void);  // plain broadcast with a fresh counter, returns it
// seal body with key and send to dst; returns the counter used
uint32_t netSendSecure(uint8_t type, const uint8_t __xdata *dst, const uint8_t __xdata *key, uint8_t keyId,
                       const uint8_t __xdata *body, uint8_t len);
// Waits up to ms for a valid frame (our PAN, unicast to us, long source); returns its type or 0 on timeout.
// Plain frames: netBody holds the payload after the type byte. Secured frames: call netOpen.
uint8_t netReceive(uint16_t ms);
bool netOpen(const uint8_t __xdata *key, uint8_t keyId);  // decrypts the frame netReceive / netTakeQueued returned
uint8_t netTakeQueued(void);  // next queued frame (no waiting): its type, 0xFF if not for us, 0 if none
// raw access to the radio queue for bursts: open the frame at the head of the queue and release it
uint8_t netQueued(void);
bool netOpenQueued(const uint8_t __xdata *key, uint8_t keyId);  // next queued frame -> netBody; false if bad
// next queued frame addressed to us: secured ones are opened with key (0 if that fails), plain ones copied;
// returns the type with netBody/netBodyLen set, or 0
uint8_t netNextQueued(const uint8_t __xdata *key, uint8_t keyId);
#endif

uint32_t rd32(const uint8_t __xdata *p);
uint16_t rd16(const uint8_t __xdata *p);
void wr32(uint8_t __xdata *p, uint32_t v);
bool elapsed(uint32_t start, uint16_t ms);  // timerGet() - start >= ms
