# Open questions

| Question | What's known | Best lead |
|---|---|---|
| Is there a hardware AES engine, and how is it started? | Candidate key/nonce RAM at 0xDF00-0xDF47; nothing started it ([aes.md](aes.md)) | MG2475 RDK code; the 0xE8/0xE9 enables; security-FIFO path |
| Page-0 SFRs 0x9D (bits 7:6), 0x9E (8 bits), 0x9F (bits 3:0), next to the UART | Writable, unused by stock and OEPL. Together they look like a 12-bit period plus 2 mode bits | The MG2470 IR TX carrier generator |
| Page-4 SFRs 0xE8 / 0xE9 | Fully writable, undocumented | The MG2470 has its extended interrupt enables EIE1/EIE2 there |
| CLKEN bit 0x40 | Settable; gates nothing found | AES clock? (MG2470 has CLK_AES_EN) |
| CLKSPEED bit 7 | No visible effect | Oscillator select (`zbs243.h` guess): measure current and frequency |
| PWM output pin and compare registers | Counter and period decoded ([timers-pwm.md](timers-pwm.md)) | Scope the free GPIOs with the block running |
| Interrupts #2, #7, #9 | Unidentified. #6 is the event timer | Enable each one and watch for flags |
| 0xE000-0xE2FF register copy: also restored on wake? | Written on every sleep | Compare registers that the sleep would otherwise lose (address filter, radio setup) before and after a wake |
| Battery gauge calibration across chips | Two chips, ±1 step apart ([analog.md](analog.md)) | More chips on a clean supply; a calibration byte in the infopage? (Stock reads one from XRAM 0xFE8D) |
| 0xDFA6 = 0xC0 in stock radio init vs 0x00 in OEPL | Effect unknown | Compare sensitivity and current |
