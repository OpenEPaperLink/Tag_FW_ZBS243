# OEPL2 tag firmware for ZBS243 tags. Builds our own modules plus OEPL drivers in place.
#   make BUILD=M2_ZBS_29_SSDVAR_BWR      (2.9" SSD1619)
#   make BUILD=M2_ZBS_16_SSDVAR_152_BWR  (1.54" SSD1619)
#   make BUILD=M2_ZBS_26_SSDVAR_BWR      (2.6" 152x296 SSD)
#   make BUILD=M2_ZBS_22_SSDVAR_BWR      (2.2" 104x212 SSD)
SDK   := ../zbs243_shared
BUILD ?= M2_ZBS_29_SSDVAR_BWR
APP   ?= main
# an accent build (ACCENT=yellow) gets its own folder
vpath g5dec.c ../third_party/g5
OUT   ?= build/$(APP)_$(BUILD)$(if $(ACCENT),_$(ACCENT))
CC     = sdcc

FLAGS  = -mmcs51 --model-large --std-c2x --opt-code-size --peep-file $(SDK)/cpu/8051/peep.def --fomit-frame-pointer
FLAGS += -DSOC_ZBS243 -D$(BUILD) -DOEPL2_TEXT $(EXTRA) --xram-loc 0xe300 --xram-size 0x1D00
ifneq ($(findstring 42_UCVAR,$(BUILD)),)
FLAGS += -DSOLUM_42_UCVAR=0x02  # not in oepl-definitions.h: OEPL treats both 4.2" variants as type 02
endif
ifneq ($(findstring 26_SSDVAR,$(BUILD)),)
FLAGS += -DSOLUM_M2_BWR_26=0x04  # not in oepl-definitions.h: OEPL1 reports the 2.6" M2 as type 04
endif
ifneq ($(findstring 22_SSDVAR,$(BUILD)),)
FLAGS += -DSOLUM_M2_BWR_22=0x03  # not in oepl-definitions.h: the 2.2" M2 is type 03 (tagtypes/03.json)
endif
ifeq ($(ACCENT),yellow)
FLAGS += -DACCENT_YELLOW
endif
ifdef OTA_URL
FLAGS += -DOTA_URL='$(OTA_URL)'
endif
FLAGS += -DOEPL_PRINTF_H='"$(SDK)/printf.h"'
ifdef QUIET
FLAGS += -DQUIET  # no UART log: the release option for boards short of flash
else ifneq ($(BUILD),SEG_UK)
FLAGS += -DNO_DIAG  # with the log several boards are full: debug builds have no diagnostics screen
endif
FLAGS += -I. -Iepd -Iinclude -I../third_party/g5 -I$(SDK) -I$(SDK)/board -I$(SDK)/soc/zbs243 -I$(SDK)/soc -I$(SDK)/cpu/8051
LDFLAGS = --code-size 0xF800

EPD_DRV = $(if $(findstring 42_UCVAR,$(BUILD)),uc-var-42,$(if $(findstring 27_UCVAR,$(BUILD)),uc-var-27,ssd-var))
ifdef ORIG_EPD
EPD_SRC = epd/orig_shim.c
EPD_ORIG = board/$(EPD_DRV).c
else
EPD_SRC = epd/$(EPD_DRV).c
endif
OEPL_SRCS = $(EPD_ORIG) soc/zbs243/soc.c soc/zbs243/wdt.c soc/zbs243/sleep.c soc/zbs243/spi.c \
            soc/zbs243/timer.c soc/zbs243/flash.c soc/zbs243/temperature.c \
            cpu/8051/aes.c $(if $(QUIET),,cpu/8051/printf.c) cpu/8051/asmUtil.c cpu/8051/cpu.c cpu/8051/random.c
ifeq ($(BUILD),SEG_UK)
# firmware updates stage the new image in internal flash behind the running one (ota.h): each at most 0x7C00. Only the
# release build (QUIET=1) is that small: a build with the log runs into the stage, so it takes no firmware updates
ifdef QUIET
CODE_MAX = 31744
else
FLAGS += -DSEG_NO_OTA
endif
# the segmented tag (Solum SLT-EM007 UK, OEPL type F0): SEM9010 segment display, no external flash, no NFC
FLAGS += -DSEG_UK -DHW_TYPE=0xF0 -DHW_STRING='"SEG_UK"' -DNO_DIAG -DEPD_SSDVAR  # EPD_SSDVAR: only for printf.c's writeCharEPD declaration (a no-op in segui.c)
endif
ifeq ($(APP)$(BUILD),mainSEG_UK)
LOCAL_SRCS = uart_zbs.c crumb.c main.c radio.c ccm8.c power.c store.c net.c entropy.c ident.c battery.c stubs.c segdisp.c segui.c image.c ota.c segcopy.c
else ifeq ($(APP),main)
LOCAL_SRCS = sdk/eeprom.c sdk/boardcommon.c uart_zbs.c crumb.c main.c radio.c ccm8.c power.c store.c net.c ui.c entropy.c image.c ident.c ota.c epdtiming.c battprobe.c battery.c nfc.c text.c screens.c stubs.c g5dec.c $(EPD_SRC)
else
LOCAL_SRCS = sdk/eeprom.c sdk/boardcommon.c uart_zbs.c crumb.c $(APP).c radio.c ccm8.c power.c store.c entropy.c stubs.c nfc.c $(EPD_SRC) $(if $(findstring seg,$(APP)),segdisp.c)
endif

ifeq ($(BUILD),SEG_UK)
OEPL_SRCS := $(filter-out cpu/8051/random.c,$(OEPL_SRCS))  # unused, and every byte counts twice here
endif
LOCAL_OBJS = $(patsubst %.c,$(OUT)/%.rel,$(LOCAL_SRCS))
OEPL_OBJS  = $(patsubst %.c,$(OUT)/oepl/%.rel,$(OEPL_SRCS))

all: $(OUT)/fw.bin

# SDCC reports a failed _Static_assert only as a warning (215): here it stops the build
$(OUT)/%.rel: %.c $(wildcard *.h) $(wildcard fonts/*.h)
	@mkdir -p $(dir $@)
	@$(CC) -c $< $(FLAGS) -o $@ 2>$@.log; r=$$?; cat $@.log >&2; \
	  if grep -q "static assertion failed" $@.log; then rm -f $@; exit 1; fi; exit $$r

$(OUT)/oepl/%.rel: $(SDK)/%.c
	@mkdir -p $(dir $@)
	$(CC) -c $< $(FLAGS) -o $@

$(OUT)/fw.ihx: $(LOCAL_OBJS) $(OEPL_OBJS)
	$(CC) $(FLAGS) $(LDFLAGS) -o $@ $^

$(OUT)/fw.bin: $(OUT)/fw.ihx
	objcopy $< $@ -I ihex -O binary
	@ls -l $@ | awk '{print "size:", $$5, "bytes"}'
	@test $$(stat -c %s $@) -le 63488 || { echo "ERROR: firmware reaches 0xF800 (the infopage backup page, store.c)"; rm -f $@; exit 1; }
	@test $$(stat -c %s $@) -le $(or $(CODE_MAX),63488) || { echo "ERROR: firmware is over $(CODE_MAX) bytes: two images no longer fit in internal flash (ota.h)"; rm -f $@; exit 1; }
	@grep -E "^(XSEG|PSEG|DSEG|ISEG)" $(OUT)/fw.map 2>/dev/null | head -0

clean:
	rm -rf build
