# Memory map

## XDATA, as the CPU sees it (MOVX)

| Range | Content |
|---|---|
| 0x0000-0xDEFF | open bus: reads 0x5E on both CFGPAGEs **[measured]** |
| 0xDF00-0xDFFF | the only MMIO: radio, sleep timer, power and analog registers. The same on CFGPAGE 0 and 4: no overlay bank found **[measured]** |
| 0xE000-0xFFFF | 8 KB RAM. **0xE000-0xE2FF is overwritten in every sleep** (but is ordinary RAM while awake), see below |

Inside 0xDF00-0xDFFF, two blocks behave like SRAM: they power up as 0xFF and are fully read/write, yet no known firmware touches them **[measured]**:

- 0xDF00-0xDF0D and 0xDF10-0xDF47: 70 bytes. 0xDF0E/0xDF0F read 0x00 and are read-only.
- 0xDFB0-0xDFB7: 8 bytes.

They are discussed in [aes.md](aes.md).

## RAM lost during sleep: 0xE000-0xE2FF

**[verified]** During every sleep (with RF wake on or off) the chip stores a copy of the registers 0xDD00-0xDFFF in 0xE000-0xE2FF. Measured examples:

- the own-MAC registers 0xDF88.. land at 0xE288;
- the PAN id 0xDF90 lands at 0xE290;
- the radio power register 0xDFF4 lands at 0xE2F4.

The rest of the RAM is kept.

This explains the long-known "a region of XMEM gets overwritten during a sleep/wake cycle". Whether the chip also restores the registers from that copy on wake has not been tested.

**While awake it is ordinary RAM.** Only contents that must survive a sleep are lost there. That makes it a good place for 768 bytes of buffers that are only live between two sleeps: a decoder's state, a frame being built, a scratch buffer. "A sleep" means every `sleepForMsec()` call, including the short ones some EPD drivers make while waiting for a refresh to finish. A buffer must not be live across those either.

OEPL links its XRAM from 0xE300 (`--xram-loc 0xe300`), so the linker never puts variables there. Transient buffers can be placed there explicitly, for example with `__xdata __at (0xE000)`.

## The two SFR pages (CFGPAGE, 0xFF)

- **[measured]** Only bit 0x04 exists, so there are two SFR pages: CFGPAGE 0 and 4.
- **[measured]** 17 SFRs differ between the pages: 0x91 0x99 0x9A 0xAD 0xAE 0xAF 0xB9-0xBE 0xE6 0xE7 0xF7 0xFB 0xFC.
- **[measured]** The radio/DMA SFRs (SETTINGS 0xC7, 0xC9-0xCE, TCON2 0xCF, 0xD1-0xD6) exist on page 4 only. On page 0 the same addresses are other peripherals: the event timer and the PWM block ([timers-pwm.md](timers-pwm.md)). These are clock-gated, so they read 0 until their CLKEN bit is set, which hid them from early scans.
- **[measured]** The debug (programming) interface's SFR reads ignore CFGPAGE. Probing pages through the debugger gives misleading "not paged" results; probe from code running on the chip.
- **[verified]** 0xDFF4 (radio power) is XDATA, so it is not banked by CFGPAGE at all.

`zbs243.h` comments `UNK_C1` as "in cfg page 4 only". The event timer that uses 0xC1-0xC3 was found working on page 0 (with CLKEN 0x02).

## Unnamed SFRs

**[measured]** These SFRs read 0 with all clocks on: 0x86 0x93 0x97 0x9C-0x9F 0xB1 0xC0 0xC2-0xC6 0xC8 0xE1-0xE5 0xE8-0xEA 0xF1-0xF6. Most were later explained (event timer, PWM). The writable leftovers are listed in [open-questions.md](open-questions.md).

## Memory as the DMA engine sees it

The DMA engine uses its own map, which reaches places MOVX cannot. See [dma.md](dma.md):

| DMA address | Content |
|---|---|
| 0xDC00-0xDD7F | open bus |
| 0xDD80-0xDDFF | SFR 0x80-0xFF (of the current CFGPAGE) |
| 0xDE00-0xDEFF | IRAM 0x00-0xFF (invisible to the CPU's MOVX) |
| 0xDF00-0xDFFF | radio registers |
| 0xE000-0xFFFF | XRAM |

So OEPL's "radio TX FIFO port at 0xDDFA" is really SFR 0xFA ([radio.md](radio.md)).

## Flash

64 KB, written in 0x400-byte pages through the flash DMA (`FPGNO` 0xD8, `FWSRC`/`FWRDST`/`FWRLEN` 0xD9-0xDE, started by TRIGGER 0x08, with CFGPAGE 4). Nothing new found here beyond `flash.c`.
