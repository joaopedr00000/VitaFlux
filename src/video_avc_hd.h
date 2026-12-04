#pragma once
/* Internal AVC API setup based on VitaIPTV's tested approach (MIT,
 * Copyright (c) 2026 emrhky), see assets/licenses/VitaIPTV.txt.
 * This is experimental; no kernel patches or mandatory plugin. */
#include <psp2/videodec.h>
#include <psp2/kernel/sysmem.h>
typedef struct {
 SceAvcdecBuf memBuf; SceUID memBufUid; SceUIntVAddr vaContext; SceUInt32 contextSize;
} vf_hd_ctrl;
int sceVideodecSetConfigInternal(SceVideodecType,SceInt32);
int sceAvcdecSetDecodeMode(SceVideodecType,SceInt32);
int sceVideodecQueryMemSizeInternal(SceVideodecType,SceVideodecQueryInitInfo*,SceUInt32*);
int sceAvcdecQueryDecoderMemSizeInternal(SceVideodecType,SceAvcdecQueryDecoderInfo*,SceAvcdecDecoderInfo*);
int sceVideodecInitLibraryWithUnmapMemInternal(SceVideodecType,vf_hd_ctrl*,SceVideodecQueryInitInfo*);
int sceAvcdecCreateDecoderInternal(SceVideodecType,SceAvcdecCtrl*,SceAvcdecQueryDecoderInfo*);
int sceAvcdecDecodeAuInternal(SceAvcdecCtrl*,SceAvcdecAu*,SceInt32*);
int sceAvcdecDecodeGetPictureWithWorkPictureInternal(SceAvcdecCtrl*,SceAvcdecArrayPicture*,SceAvcdecArrayPicture*,SceInt32*);
SceUID sceCodecEngineOpenUnmapMemBlock(void*,SceSize);
int sceCodecEngineCloseUnmapMemBlock(SceUID);
SceUIntVAddr sceCodecEngineAllocMemoryFromUnmapMemBlock(SceUID,SceUInt32,SceUInt32);
int sceCodecEngineFreeMemoryFromUnmapMemBlock(SceUID,SceUIntVAddr);
