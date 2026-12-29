// The two fonts of this board (text.c includes this, nothing else): DejaVu Sans for small text, DejaVu Sans Bold (a reduced character set,
// fonts/mkfont.py LARGE) for the large lines. Remake with fonts/make.sh.
#include "tagtype.h"
#if SCREEN_WIDTH == 400  // 4.2" 400 x 300
#include "fonts/dv20.h"
#include "fonts/dvb40.h"
#define FONT_SMALL (&dv20)
#define FONT_LARGE (&dvb40)
#elif SCREEN_WIDTH == 176  // 2.7" 264 x 176
#include "fonts/dv16.h"
#include "fonts/dvb32.h"
#define FONT_SMALL (&dv16)
#define FONT_LARGE (&dvb32)
#elif SCREEN_HEIGHT == 296 && SCREEN_WIDTH == 152  // 2.6" 296 x 152
#include "fonts/dv15.h"
#include "fonts/dvb30.h"
#define FONT_SMALL (&dv15)
#define FONT_LARGE (&dvb30)
#elif SCREEN_HEIGHT == 296  // 2.9" 296 x 128
#include "fonts/dv14.h"
#include "fonts/dvb28.h"
#define FONT_SMALL (&dv14)
#define FONT_LARGE (&dvb28)
#else  // 1.54" 152 x 152, 2.2" 212 x 104
#include "fonts/dv12.h"
#include "fonts/dvb22.h"
#define FONT_SMALL (&dv12)
#define FONT_LARGE (&dvb22)
#endif
