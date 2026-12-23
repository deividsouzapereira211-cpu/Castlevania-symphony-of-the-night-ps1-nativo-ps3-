#pragma once
#include <ppu-types.h>
struct gcmContextData { int x; };
typedef struct { u32 conversion, format, origin, operation, interp, clipX, clipY, clipW, clipH, outX, outY, outW, outH, ratioX, ratioY, inX, inY, inW, inH, offset, pitch; } gcmTransferScale;
typedef struct { u32 format, pitch, offset; } gcmTransferSurface;
enum { GCM_TRANSFER_LOCAL_TO_LOCAL, GCM_TRANSFER_CONVERSION_TRUNCATE, GCM_TRANSFER_SCALE_FORMAT_A8R8G8B8, GCM_TRANSFER_ORIGIN_CORNER,
  GCM_TRANSFER_OPERATION_SRCCOPY_AND, GCM_TRANSFER_INTERPOLATOR_NEAREST, GCM_TRANSFER_SURFACE_FORMAT_A8R8G8B8, GCM_TRANSFER_SURFACE,
  GCM_CLEAR_R=1, GCM_CLEAR_G=2, GCM_CLEAR_B=4, GCM_CLEAR_A=8, GCM_CLEAR_S=16, GCM_CLEAR_Z=32,
  GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_FUNC_ADD, GCM_TRUE=1 };
void rsxSetTransferImage(gcmContextData*, ...);
u32 rsxGetFixedUint16(float); s32 rsxGetFixedSint32(float);
void rsxSetTransferData(gcmContextData*, ...);
void rsxSetTransferScaleMode(gcmContextData*, u32, u32);
void rsxSetTransferScaleSurface(gcmContextData*, gcmTransferScale*, gcmTransferSurface*);
void *rsxMemalign(u32, u32); int rsxAddressToOffset(void*, u32*);
void gcmSetWaitFlip(gcmContextData*); void rsxFinish(gcmContextData*, u32);
void rsxSetClearColor(gcmContextData*, u32); void rsxSetClearDepthStencil(gcmContextData*, u32); void rsxClearSurface(gcmContextData*, u32);
void rsxSetBlendFunc(gcmContextData*, u32, u32, u32, u32); void rsxSetBlendEquation(gcmContextData*, u32, u32); void rsxSetBlendEnable(gcmContextData*, u32);
