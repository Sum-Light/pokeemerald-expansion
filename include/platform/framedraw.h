#ifndef GUARD_FRAMEDRAW_H
#define GUARD_FRAMEDRAW_H

#include <stdint.h>

void DrawFrame(uint16_t *pixels);
void DrawFrameLayers(uint16_t *basePixels, uint16_t *overlayPixels);
#endif
