# Radio

## The FIFO port is SFR 0xFA

**[verified]** OEPL's `RADIO_GOTLEN` (SFR 0xFA) is the radio's FIFO data register. OEPL pushes TX frames by DMA to "0xDDFA", which is that SFR seen through the DMA map ([dma.md](dma.md)). The CPU can use it directly, without DMA:

- **TX:** strobe `RADIO_command = LOAD_TX_FIFO` (0xDF48 = 0xCB), then write the length byte and the frame (without CRC) to SFR 0xFA. 42 bytes take about 77 µs at CLKSPEED 0x01.
- **RX:** after `RADIO_IRQ4_pending` & 0x20 (frame received), the first read of 0xFA gives the length. Then read it `len` more times: frame, RSSI, status. Bit 7 of the status byte = CRC ok. 42 bytes take about 82 µs.

Both directions were verified end to end between two tags.

## Command strobes (0xDF48)

**[measured]**

- OEPL uses 0xC1, 0xC2, 0xC6, 0xC7, 0xC8 and 0xCB.
- Of the others, 0xC3 changes the RF state `RADIO_curRfState` (0xDF9B, 0x00 → 0x30), and 0xCA clears bit 2 of 0xDFFC.
- 0xC0, 0xC4, 0xC5, 0xC9 and 0xCC-0xCF had no visible effect.
- A sweep of all 253 other command values changed nothing in the DF00-DF47 block.

## Other radio-block registers

- **[measured]** 0xDFA3 changes on every read. It is most likely the RNG inherited from the MG2470, which has a 32-bit RNG there. It is usable as an entropy source; whiten it before use.
- **[measured]** Setting 0xDF99 bit 3 makes the TX-done/ACK-time report disappear (the frame is still sent), so it is ACK-related.
- **[measured]** These writable registers are never referenced by OEPL: 0xDF50 (bit 7), 0xDF82, 0xDF99 (bits 2-3), 0xDFA2, 0xDFA4, 0xDFAB, 0xDFAC, 0xDFAE, 0xDFB0-0xDFB7, 0xDFBF (bits 1-2), 0xDFD6 (bit 0), 0xDFE0, 0xDFE6 (the battery gauge, [analog.md](analog.md)), 0xDFF1, 0xDFF2, 0xDFF5-0xDFFA.
- **[measured]** Address filter: own MAC 0xDF88-0xDF8F, PAN id 0xDF90-0xDF91, short address 0xDF92-0xDF93. This is the same order as the MG2470's EXTADDR/PANID/SHORTADDR, at another offset.

## Stock vs OEPL radio init

**[measured]** The stock SoluM firmware's radio init (1.54" tag, at 0x7FBF) is the same as OEPL's:

- the page-4 init sequence;
- strobe 0xC1;
- 0xDFC1..0xDFE2 written from a table;
- strobes 0xC8, 0xC7, 0xC6;
- `RADIO_unk_AF` = 0x60.

There are a few differences:

- stock writes `RADIO_unk_A6` = 0xC0, where OEPL writes 0x00;
- some RF calibration values (0xDFC3, 0xDFCB, 0xDFC9) differ.

The stock firmware also reads three DF registers that OEPL never touches:

- 0xDF50, once;
- 0xDFE6, the battery gauge;
- 0xDFFA, once.

Its measurement code also reads 0xDFE3-0xDFE5 and 0xDFF3.
