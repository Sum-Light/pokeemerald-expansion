#include "platform/map_3d_renderer.h"
#include "gba/types.h"
#include "gba/gba.h"
#include "main.h"

struct Main gMain;

void CB2_Overworld(void)
{}

void CB2_OverworldBasic(void)
{}

void Map3DRenderer_OnMapLoaded(unsigned short mapGroup, unsigned short mapNum)
{
    (void)mapGroup;
    (void)mapNum;
}

void Map3DRenderer_AdjustPitch(int wheelSteps)
{
    (void)wheelSteps;
}

bool Map3DRenderer_SyncMap(void)
{
    return false;
}

void Map3DRenderer_Render(SDL_Renderer *renderer, const SDL_Rect *viewport)
{
    (void)renderer;
    (void)viewport;
}

void Map3DRenderer_Shutdown(void)
{}
