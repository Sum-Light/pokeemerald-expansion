#ifndef GUARD_PLATFORM_MAP_3D_COLLISION_H
#define GUARD_PLATFORM_MAP_3D_COLLISION_H

#include <stdbool.h>

#include "gba/types.h"

#ifdef PLATFORM_SDL2

// A field-level override. Missing bits inherit the normal GBA map value.
#define MAP_3D_COLLISION_OVERRIDE  (1 << 0)
#define MAP_3D_BEHAVIOR_OVERRIDE   (1 << 1)
#define MAP_3D_ELEVATION_OVERRIDE  (1 << 2)

struct Map3DCollisionCell
{
    u16 mapId;
    s16 x;
    s16 y;
    u8 flags;
    u8 collision;
    u8 behavior;
    u8 elevation;
};

struct Map3DOcclusionCell
{
    u16 mapId;
    s16 x;
    s16 y;
    u16 instanceId;
    u8 mode;
};

void Map3DCollision_OnMapLoaded(u16 mapGroup, u16 mapNum);
bool Map3DCollision_Get(s32 x, s32 y, struct Map3DCollisionCell *out);
// Collects every model instance with an explicit ordering value at this map
// cell. Mode 1 keeps the object in front; mode 2 redraws that model in front.
int Map3DOcclusion_Collect(s32 x, s32 y, u16 *instanceIds, u8 *modes, int capacity);

#endif
#endif
