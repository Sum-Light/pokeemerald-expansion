#ifndef GUARD_FRAMEDRAW_H
#define GUARD_FRAMEDRAW_H

#include <stdint.h>

void DrawFrame(uint16_t *pixels);
void DrawFrameLayers(uint16_t *basePixels, uint16_t *overlayPixels);
void DrawFrameLayersWithObjectMask(uint16_t *basePixels, uint16_t *overlayPixels,
                                   uint8_t *objectMask);
#ifdef PORTABLE
void FrameDraw_SetOamObjectEvents(const uint8_t *objectEvents, uint32_t count);
#endif
#endif
