#pragma once
#include <ppu-types.h>
enum { SYSUTIL_EVENT_SLOT0, SYSUTIL_EXIT_GAME, SYSUTIL_DRAW_BEGIN, SYSUTIL_DRAW_END };
typedef void (*sysutil_callback)(u64, u64, void*);
int sysUtilRegisterCallback(int, sysutil_callback, void*); int sysUtilUnregisterCallback(int); int sysUtilCheckCallback();
