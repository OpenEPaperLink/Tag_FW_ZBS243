# Changelog

Newest first. One line per finding or correction, with the page it went to.

- 2026-12-29: EPD driver bugs: UC `loadRawBitmap()` sends one byte too many, `uc-var-27.c` `clearScreen()` sends 4× the bytes, `selectLUT()` doesn't check its malloc, unused `waveformbuffer` ([sdk/board-epd.md](sdk/board-epd.md)).

- 2026-12-29: Correction: 0xE000-0xE2FF is ordinary RAM while awake; only contents that must survive a sleep are lost there ([memory-map.md](memory-map.md), [firmware-pitfalls.md](firmware-pitfalls.md), `zbs243_ext.h`).

- 2026-12-29: SDK reference ([sdk/](sdk/README.md)): every register in `zbs243.h`; every file and function in `zbs243_shared/`; the sharp edges found by reading the code (radio TX without timeout, `radioRxFlush()` indices, EPD sleep timeouts in the wrong units, updater without verification, EEPROM waits without timeout).

- 2026-12-29: First version, from probing sessions on 27-28 Dec 2026:
  - memory map, CFGPAGE pages, RAM lost in sleep ([memory-map.md](memory-map.md));
  - CLKEN map, CLKSPEED, sleep and RF wake ([clocks-power-sleep.md](clocks-power-sleep.md));
  - DMA engine ([dma.md](dma.md));
  - radio FIFO via SFR 0xFA and the RNG ([radio.md](radio.md));
  - event timer and PWM ([timers-pwm.md](timers-pwm.md));
  - DFE6 battery gauge with a two-chip calibration, and the temperature ADC ([analog.md](analog.md));
  - status of the AES hunt ([aes.md](aes.md));
  - pitfalls ([firmware-pitfalls.md](firmware-pitfalls.md)).
