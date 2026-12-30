// Found before OEPL's printf.h (through -I.): a QUIET=1 build drops every log line (pr) and printf.c, ~4-5 KB of
// flash. pr() arguments must not do work that matters (only the UC27_TUNE test dumps read registers in them).
#ifndef OEPL2_PRINTF_H
#define OEPL2_PRINTF_H
#include OEPL_PRINTF_H
#ifdef QUIET
#define pr(...) ((void)0)
#endif
#endif
