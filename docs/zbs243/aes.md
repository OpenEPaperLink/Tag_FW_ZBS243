# Hardware AES: status of the hunt

**Status: not found.** No firmware we know of uses a hardware AES engine:

- the stock segment tag and graphical tag dumps contain no S-box, no round constants and no key schedule;
- OEPL doesn't use one;
- Dmitry Grinberg notes "I know the chip has an AES accelerator unit", without registers.

Software AES-128 works fine instead: about 2.4 ms per block on the 8051 at CLKSPEED 0x01.

## What the ancestor has (MG2470B datasheet, ADS0403 V1.8)

The AES-128 engine is part of the MAC security block, in XDATA at 0x2100-0x219F:

| Register | MG2470 address | Function |
|---|---|---|
| KEY0 / KEY1 | 0x2100 / 0x2130 | two 16-byte keys |
| RXNONCE / TXNONCE | 0x2110 / 0x2140 | 13-byte nonces (8-byte source address, 4-byte frame counter, key sequence) |
| EXTADDR / PANID / SHORTADDR | +0x50 / +0x58 / +0x5A | address filter |
| MACSTS | 0x2180 | ENC_DONE (bit 2), DEC_DONE (bit 1) |
| MACRST | 0x2190 | bit 4 resets the AES engine |
| SECCTRL | 0x2193 | key selects, SEC_M, SEC_MODE (CBC-MAC / CTR / CCM) |
| TXL / RXL | 0x2194 / 0x2195 | offsets / lengths for TX / RX |
| SECMAP | 0x219F | overlays the security FIFO on the MAC FIFO |

- The MG2470 has **no standalone "encrypt this block" trigger.** Frames are encrypted while they move through the security TX FIFO into the TX FIFO, and decrypted on RX.
- The end of an operation shows as MACSTS ENC_DONE/DEC_DONE plus the AES interrupt.
- A clock gate exists: CLK_AES_EN / CLK_AES_FR_EN, at 0x2780/0x2781.
- The extended interrupt enables EIE1/EIE2 sit at SFR 0xE8/0xE9, and EIE1 bit 2 enables AES-done.

## The best candidate on the ZBS243

The 70 bytes of SRAM-like registers at 0xDF00-0xDF47 **[measured]**:

- they power up as 0xFF and are fully writable, except 0xDF0E/0xDF0F, which read 0x00 and are read-only (status?);
- no firmware references them;
- the radio's TX and RX neither touch them nor are disturbed by random contents.

The layout fits the MG2470 security RAM: KEY0 +0x00, RXNONCE +0x10, KEY1 +0x30, TXNONCE +0x40. The ZBS243 keeps its address filter at 0xDF88/0xDF90/0xDF92: the same order as the MG2470, at another offset.

**[open]** The page-4 SFRs 0xE8/0xE9 are fully writable and undocumented. They could be leftovers of EIE1/EIE2.

## Tried, with no result

In all tests the block was searched for AES(0, 0) = 66E94BD4... in the DF window and in XRAM.

- **Zero key and nonce, every TRIGGER bit** except 0x08 (flash), radio off and on: nothing. TX DMA with the radio up reset the tag.
- **Single bits in 12 candidate control registers,** radio up, with and without TRIGGER 0x01: no reaction.
- **Every unused command strobe** 0xC0-0xCF, and all 253 command values: no AES output, and the block was untouched.
- **Live packets** with each of 0xDFA2, 0xDFA4, 0xDFAB, 0xDFAC, 0xDFAE, 0xDF82, 0xDFE0 and 0xDFE6 set to 01, 02, 03, 0E, 12, 40 or 80, plus 0xDF50 bit 7, 0xDF99 bits 2/3, 0xDFBF bits 1/2 and 0xDFD6 bit 0: every frame arrived unchanged.
- **Mode/offset pairs:** a mode register from the set above × CTR, CCM, CBC-MAC or CCM M=8, an offset register (another of the set, 9 header bytes), CLKEN |= 0x46, a zero key and nonce: 120 frames, all unchanged.
- **Clock-gate candidates:** each unset bit of 0xDFF1, 0xDFF2, 0xDFF5-0xDFF8, 0xDFFA-0xDFFC, 0xDFE0, 0xDFE6, 0xDF50, 0xDFD6 and 0xDFBF, followed by candidate strobes: nothing woke up. None of these bits hangs the CPU.
- **CLKEN 0x40** (the unexplained clock bit) off and on, in combination with the above: no effect.

## What would settle it

- MG2475 reference code (RadioPulse RDK), which would give the real mode and start sequence.
- A ZBS243 firmware from another vendor that uses the engine.
- Otherwise, a sweep of the 0xE8/0xE9 enables combined with SECCTRL-like values in the 0xDF8x-0xDFAx registers. The reasoning: the MG2470 needs the security FIFO path, and a frame has to flow through it.
