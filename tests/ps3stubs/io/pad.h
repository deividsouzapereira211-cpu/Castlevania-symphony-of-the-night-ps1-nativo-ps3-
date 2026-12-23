#pragma once
#include <ppu-types.h>
#define MAX_PADS 7
typedef struct { u32 status[MAX_PADS]; } padInfo;
typedef struct { u16 len; u16 BTN_SELECT, BTN_START, BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_L1, BTN_R1, BTN_L2, BTN_R2, BTN_TRIANGLE, BTN_CIRCLE, BTN_CROSS, BTN_SQUARE; } padData;
int ioPadInit(u32); int ioPadGetInfo(padInfo*); int ioPadGetData(u32, padData*);
