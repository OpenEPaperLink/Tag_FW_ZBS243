#ifndef _ENTROPY_H_
#define _ENTROPY_H_
#include <stdint.h>
// Entropy pool: AES-CBC-MAC over noisy samples. Sources: temperature-ADC LSBs, the DFA3 RNG register,
// radio RSSI (radio must be on), timer-0 jitter against the ADC conversion time.
void entropyInit(void);
void entropyAdd(uint8_t b);
void entropyGather(uint16_t rounds, uint8_t radioOn);
void entropyFinish(uint8_t __xdata *out16);  // pool digest; the pool keeps running
#endif
