#include "platform/map_3d_renderer.h"
#include "platform/map_3d_collision.h"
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

void Map3DCollision_OnMapLoaded(unsigned short mapGroup, unsigned short mapNum)
{
    (void)mapGroup;
    (void)mapNum;
}

bool Map3DCollision_Get(s32 x, s32 y, struct Map3DCollisionCell *out)
{
    (void)x;
    (void)y;
    (void)out;
    return false;
}

int Map3DOcclusion_Collect(s32 x, s32 y, u16 *instanceIds, u8 *modes, int capacity)
{
    (void)x;
    (void)y;
    (void)instanceIds;
    (void)modes;
    (void)capacity;
    return 0;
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

void Map3DRenderer_RenderObjectOcclusion(SDL_Renderer *renderer, const SDL_Rect *viewport,
                                        const unsigned char *objectMask)
{
    (void)renderer;
    (void)viewport;
    (void)objectMask;
}

void Map3DRenderer_Shutdown(void)
{}
