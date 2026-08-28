#ifndef GUARD_PLATFORM_MAP_3D_RENDERER_H
#define GUARD_PLATFORM_MAP_3D_RENDERER_H

#ifdef PLATFORM_SDL2

#include <stdbool.h>
#include <SDL2/SDL.h>

void Map3DRenderer_OnMapLoaded(unsigned short mapGroup, unsigned short mapNum);
void Map3DRenderer_AdjustPitch(int wheelSteps);
bool Map3DRenderer_SyncMap(void);
void Map3DRenderer_Render(SDL_Renderer *renderer, const SDL_Rect *viewport);
void Map3DRenderer_RenderObjectOcclusion(SDL_Renderer *renderer, const SDL_Rect *viewport,
                                        const unsigned char *objectMask);
void Map3DRenderer_Shutdown(void);

#endif
#endif // GUARD_PLATFORM_MAP_3D_RENDERER_H
