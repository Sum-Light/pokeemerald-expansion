#ifndef GUARD_PLATFORM_H
#define GUARD_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

#include "gba/types.h"

struct SiiRtcInfo;

bool Platform_Init(const char *title, int scale, bool hidden);
void Platform_Shutdown(void);
void Platform_RequestQuit(void);
void Platform_ExitGameThread(void) __attribute__((noreturn));
bool Platform_PumpEvents(void);
bool Platform_IsQuitRequested(void);
bool Platform_PresentFrame(void);
bool Platform_PresentPendingFrame(void);
bool Platform_IsFramePending(void);
bool Platform_ReadPixel(int x, int y, uint32_t *pixel);
void Platform_OnMapLoaded(u16 mapGroup, u16 mapNum);
u16 Platform_GetKeyInput(void);
bool Platform_IsNoClipEnabled(void);
bool Platform_TakeMapWarpRequest(u8 *mapGroup, u8 *mapNum);
// Host-only pacing controls. They are no-ops outside PLATFORM_SDL2 and are
// intentionally separate from the GBA key register state.
u32 Platform_GetSpeedMultiplier(void);
bool Platform_IsFastForward(void);
bool Platform_InitSave(const char *path);
bool Platform_FlushSave(void);
void Platform_StoreSaveFile(void);
void Platform_ReadFlash(u16 sectorNum, u32 offset, u8 *dest, u32 size);
bool Platform_RtcReset(void);
bool Platform_RtcGetStatus(struct SiiRtcInfo *rtc);
bool Platform_RtcSetStatus(const struct SiiRtcInfo *rtc);
bool Platform_RtcGetDateTime(struct SiiRtcInfo *rtc);
bool Platform_RtcSetDateTime(const struct SiiRtcInfo *rtc);
bool Platform_RtcGetTime(struct SiiRtcInfo *rtc);
bool Platform_RtcSetTime(const struct SiiRtcInfo *rtc);
u64 Platform_GetGbaCycleCount(void);
void Platform_CycleCountStart(void);
u32 Platform_CycleCountEnd(void);
// Queues one target-layout stereo DirectSound block. The GBA stores FIFO A
// (right) and FIFO B (left) in separate halves; SDL interleaves them.
void Platform_QueueAudio(const s8 *right, const s8 *left, u32 sampleCount,
                         u32 sampleRate);

#endif // GUARD_PLATFORM_H
