#include "platform/map_3d_collision.h"

#ifdef PLATFORM_SDL2

#include "global.h"
#include "fieldmap.h"
#include "overworld.h"

#include "../data/map_3d_collision.inc.c"

static u16 sLoadedMapId = 0xFFFF;

static bool ResolveMapTile(s32 x, s32 y, u16 *mapId, s16 *mapX, s16 *mapY)
{
    s32 localX = x - MAP_OFFSET;
    s32 localY = y - MAP_OFFSET;
    const struct MapConnection *connection;
    const struct MapHeader *connected;

    if (localX >= 0 && localY >= 0
     && localX < gMapHeader.mapLayout->width
     && localY < gMapHeader.mapLayout->height)
    {
        *mapId = sLoadedMapId;
        *mapX = localX;
        *mapY = localY;
        return true;
    }
    connection = GetMapConnectionAtPos(x, y);
    if (!connection)
        return false;
    connected = Overworld_GetMapHeaderByGroupAndId(connection->mapGroup, connection->mapNum);
    if (!connected || !connected->mapLayout)
        return false;
    *mapId = connection->mapNum | (connection->mapGroup << 8);
    switch (connection->direction)
    {
    case CONNECTION_SOUTH:
        *mapX = localX - connection->offset;
        *mapY = localY - gMapHeader.mapLayout->height;
        break;
    case CONNECTION_NORTH:
        *mapX = localX - connection->offset;
        *mapY = connected->mapLayout->height + localY;
        break;
    case CONNECTION_WEST:
        *mapX = connected->mapLayout->width + localX;
        *mapY = localY - connection->offset;
        break;
    case CONNECTION_EAST:
        *mapX = localX - gMapHeader.mapLayout->width;
        *mapY = localY - connection->offset;
        break;
    default:
        return false;
    }
    return *mapX >= 0 && *mapY >= 0
        && *mapX < connected->mapLayout->width
        && *mapY < connected->mapLayout->height;
}

void Map3DCollision_OnMapLoaded(u16 mapGroup, u16 mapNum)
{
    sLoadedMapId = mapNum | (mapGroup << 8);
}

bool Map3DCollision_Get(s32 x, s32 y, struct Map3DCollisionCell *out)
{
    int i;
    u16 mapId;
    s16 mapX;
    s16 mapY;
    if (!out)
        return false;
    if (!ResolveMapTile(x, y, &mapId, &mapX, &mapY))
        return false;
    for (i = 0; i < MAP_SCENE_COLLISION_COUNT; i++)
    {
        const struct Map3DCollisionCell *cell = &sMapSceneCollision[i];
        if (cell->mapId == mapId && cell->x == mapX && cell->y == mapY)
        {
            *out = *cell;
            return true;
        }
    }
    return false;
}

int Map3DOcclusion_Collect(s32 x, s32 y, u16 *instanceIds, u8 *modes, int capacity)
{
    int i;
    int count = 0;
    u16 mapId;
    s16 mapX;
    s16 mapY;
    if (!instanceIds || !modes || capacity <= 0
     || !ResolveMapTile(x, y, &mapId, &mapX, &mapY))
        return 0;
    for (i = 0; i < MAP_SCENE_OCCLUSION_COUNT; i++)
    {
        const struct Map3DOcclusionCell *cell = &sMapSceneOcclusion[i];
        if (cell->mapId == mapId && cell->x == mapX && cell->y == mapY)
        {
            if (count < capacity)
            {
                instanceIds[count] = cell->instanceId;
                modes[count] = cell->mode;
                count++;
            }
        }
    }
    return count;
}

#endif
