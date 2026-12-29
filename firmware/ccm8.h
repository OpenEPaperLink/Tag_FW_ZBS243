#ifndef _CCM8_H_
#define _CCM8_H_
// AES-128-CCM, RFC 3610 with M = 8 (8-byte MIC), L = 2, 13-byte nonce. aad up to 255 bytes, data up to 255 bytes.
#include <stdbool.h>
#include <stdint.h>

#define CCM_MIC_LEN 8
#define CCM_NONCE_LEN 13

// out = ciphertext(dlen) | MIC(8). out may equal data.
void ccmEncrypt(const uint8_t __xdata *key, const uint8_t __xdata *nonce, const uint8_t __xdata *aad, uint8_t alen,
                const uint8_t __xdata *data, uint8_t dlen, uint8_t __xdata *out);
// in = ciphertext(dlen) | MIC(8); out = plaintext (may equal in). Returns true when the MIC matches.
void ccmS0Tail(uint8_t __xdata *out);  // 8 bytes, see ccm8.c
bool ccmDecrypt(const uint8_t __xdata *key, const uint8_t __xdata *nonce, const uint8_t __xdata *aad, uint8_t alen,
                const uint8_t __xdata *in, uint8_t dlen, uint8_t __xdata *out);
// one raw AES-128 block encryption (in place)
void aesBlock(const uint8_t __xdata *key, uint8_t __xdata *block);
#endif
