// The EPD driver for this board: OEPL's SSD16xx driver, or the UltraChip one for the 4.2" UC variant.
#ifndef _SCREEN_H_
#define _SCREEN_H_
#include "tagtype.h"
#if defined(EPD_UCVAR42)
#include "uc-var-42.h"
#elif defined(EPD_UCVAR27)
#include "uc-var-27.h"
#else
#include "ssd-var.h"
#endif
#include "epdsafe.h"
#endif
