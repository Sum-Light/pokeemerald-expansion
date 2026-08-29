#include "platform/map_3d_renderer.h"

#ifdef PLATFORM_SDL2

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "field_camera.h"
#include "overworld.h"
#include "platform/map_3d_collision.h"
#include "constants/maps.h"
#include "third_party/cJSON.h"

#define MAP_3D_MAX_ASSETS 128
#define MAP_3D_MAX_INSTANCES 256
#define MAP_3D_MAX_PRIMITIVES 32
#define MAP_3D_MAX_ASSET_VERTICES 131072
#define MAP_3D_MAX_ASSET_INDICES 196608
#define MAP_3D_DEFAULT_PITCH 50.0f
#define MAP_3D_MIN_PITCH 25.0f
#define MAP_3D_MAX_PITCH 85.0f
#define MAP_3D_PITCH_STEP 5.0f
#define MAP_3D_PIXELS_PER_TILE 16.0f
#define MAP_3D_CACHE_WIDTH (DISPLAY_WIDTH * 6)
#define MAP_3D_CACHE_HEIGHT (DISPLAY_HEIGHT * 8)
struct MapScene
{
    u16 mapId;
    float worldX;
    float worldY;
    float worldZ;
    float groundHeight;
    u16 batchStart;
    u16 batchCount;
};

struct MapSceneBatch
{
    u16 assetIndex;
    u16 runtimeInstanceId;
    s32 renderLayer;
};

#include "../data/map_scenes.inc.c"

struct Map3DPrimitive
{
    int firstIndex;
    int indexCount;
    Uint32 *texturePixels;
    int textureWidth;
    int textureHeight;
    bool alphaBlend;
    float alphaCutoff;
    Uint8 colorFactorR;
    Uint8 colorFactorG;
    Uint8 colorFactorB;
    Uint8 colorFactorA;
};

struct Map3DAsset
{
    char *path;
    float *positions;
    float *uvs;
    int *indices;
    int vertexCount;
    int indexCount;
    int primitiveCount;
    struct Map3DPrimitive primitives[MAP_3D_MAX_PRIMITIVES];
};

struct Map3DInstance
{
    int assetIndex;
    float x;
    float y;
    float z;
    float rotationX;
    float rotationY;
    float rotationZ;
    float scaleX;
    float scaleY;
    float scaleZ;
    float sinX;
    float cosX;
    float sinY;
    float cosY;
    float sinZ;
    float cosZ;
    u16 runtimeInstanceId;
    s32 renderLayer;
};

static struct Map3DAsset sAssets[MAP_3D_MAX_ASSETS];
static struct Map3DInstance sInstances[MAP_3D_MAX_INSTANCES];
static int sAssetCount;
static int sInstanceCount;
static s16 sLoadedGroup = -1;
static s16 sLoadedNum = -1;
static SDL_atomic_t sPendingMap = { -1 };
static bool sActive;
static SDL_Vertex *sProjectedVertices;
static float *sProjectedDepths;
static int sProjectedCapacity;
static Uint32 *sColorBuffer;
static Uint32 *sOcclusionColorBuffer;
static float *sOcclusionDepthBuffer;
static float *sDepthBuffer;
static u16 *sInstanceOwnerBuffer;
static Uint32 *sPlayerOcclusionBuffer;
static SDL_Texture *sSceneTexture;
static SDL_Texture *sPlayerOcclusionTexture;
static SDL_Renderer *sSceneRenderer;
static char *sRuntimeRoot;
static bool sSceneDirty = true;
static bool sSceneAnchorValid;
static float sSceneAnchorX;
static float sSceneAnchorZ;
static float sPitchDegrees = MAP_3D_DEFAULT_PITCH;
static bool sResidentScenes[MAP_SCENE_COUNT];
static SDL_Rect sLastSource;
static bool sLastSourceValid;

static const struct MapScene *GetMapScene(u16 mapGroup, u16 mapNum)
{
    u16 mapId = mapNum | (mapGroup << 8);
    int i;
    for (i = 0; i < MAP_SCENE_COUNT; i++)
        if (sMapScenes[i].mapId == mapId)
            return &sMapScenes[i];
    return NULL;
}

static const char *GetMap3DAssetPath(u16 assetIndex)
{
    if (assetIndex >= MAP_SCENE_ASSET_COUNT)
        return NULL;
    return sMapSceneAssetPaths[assetIndex];
}

static const struct MapHeader *GetMapHeader(u16 mapGroup, u16 mapNum)
{
    return Overworld_GetMapHeaderByGroupAndId(mapGroup, mapNum);
}

/* gSaveBlock1Ptr->pos is advanced when a 16-pixel camera step starts.  The
 * signed camera phase then describes the remainder of that step. */
static float ContinuousTilePosition(s16 tile, s32 pixelPhase)
{
    if (pixelPhase > 0)
        return (float)tile - 1.0f + (float)pixelPhase / 16.0f;
    if (pixelPhase < 0)
        return (float)tile + 1.0f + (float)pixelPhase / 16.0f;
    return (float)tile;
}

static int ResidentSceneSlot(const struct MapScene *scene)
{
    if (!scene || scene < sMapScenes || scene >= sMapScenes + MAP_SCENE_COUNT)
        return -1;
    return (int)(scene - sMapScenes);
}

static void ClearSceneInstances(void)
{
    sInstanceCount = 0;
    sSceneDirty = true;
    sSceneAnchorValid = false;
    memset(sResidentScenes, 0, sizeof(sResidentScenes));
}

static void ClearAssetCache(void)
{
    int i;
    int primitiveIndex;
    for (i = 0; i < sAssetCount; i++)
    {
        for (primitiveIndex = 0; primitiveIndex < sAssets[i].primitiveCount; primitiveIndex++)
            free(sAssets[i].primitives[primitiveIndex].texturePixels);
        free(sAssets[i].path);
        free(sAssets[i].positions);
        free(sAssets[i].uvs);
        free(sAssets[i].indices);
    }
    memset(sAssets, 0, sizeof(sAssets));
    sAssetCount = 0;
}

static char *DuplicateString(const char *value)
{
    size_t length;
    char *copy;
    if (!value) return NULL;
    length = strlen(value) + 1;
    copy = malloc(length);
    if (copy) memcpy(copy, value, length);
    return copy;
}

static unsigned char *ReadFile(const char *path, size_t *sizeOut)
{
    SDL_RWops *file = SDL_RWFromFile(path, "rb");
    Sint64 size;
    unsigned char *data;
    if (!file) return NULL;
    size = SDL_RWsize(file);
    if (size <= 0) { SDL_RWclose(file); return NULL; }
    data = malloc((size_t)size + 1);
    if (!data || SDL_RWread(file, data, 1, (size_t)size) != (size_t)size) {
        free(data); SDL_RWclose(file); return NULL;
    }
    SDL_RWclose(file);
    data[size] = 0;
    if (sizeOut) *sizeOut = (size_t)size;
    return data;
}

static char *JoinPath(const char *base, const char *relative)
{
    size_t length = strlen(base) + strlen(relative) + 2;
    char *path = malloc(length);
    if (path) SDL_snprintf(path, length, "%s/%s", base, relative);
    return path;
}

static bool CanOpenFile(const char *path)
{
    SDL_RWops *file = SDL_RWFromFile(path, "rb");
    if (!file)
        return false;
    SDL_RWclose(file);
    return true;
}

static bool IsRuntimeRoot(const char *root)
{
    char *manifestPath;
    bool valid;
    if (!root || !root[0])
        return false;
    manifestPath = JoinPath(root, "manifest.json");
    if (!manifestPath)
        return false;
    valid = CanOpenFile(manifestPath);
    free(manifestPath);
    return valid;
}

static char *ResolveRuntimeRoot(void)
{
#ifdef __ANDROID__
    return DuplicateString("maps/runtime");
#else
    const char *override = SDL_getenv("POKEEMERALD_MAP_ASSET_ROOT");
    char *basePath;
    char *candidate;
    if (IsRuntimeRoot(override))
        return DuplicateString(override);
    basePath = SDL_GetBasePath();
    if (basePath)
    {
        candidate = JoinPath(basePath, "resources/maps/runtime");
        if (IsRuntimeRoot(candidate))
        {
            SDL_free(basePath);
            return candidate;
        }
        free(candidate);
        candidate = JoinPath(basePath, "../../resources/maps/runtime");
        SDL_free(basePath);
        if (IsRuntimeRoot(candidate))
            return candidate;
        free(candidate);
    }
    if (IsRuntimeRoot("resources/maps/runtime"))
        return DuplicateString("resources/maps/runtime");
    return NULL;
#endif
}

static const char *GetRuntimeRoot(void)
{
    if (!sRuntimeRoot)
    {
        sRuntimeRoot = ResolveRuntimeRoot();
        if (!sRuntimeRoot)
            fprintf(stderr,
                    "3D map assets were not found. Set POKEEMERALD_MAP_ASSET_ROOT "
                    "to the resources/maps/runtime directory.\n");
    }
    return sRuntimeRoot;
}

static int JsonInt(cJSON *object, const char *name, int fallback)
{
    cJSON *value = cJSON_GetObjectItem(object, name);
    return cJSON_IsNumber(value) ? value->valueint : fallback;
}

static const char *JsonString(cJSON *object, const char *name)
{
    cJSON *value = cJSON_GetObjectItem(object, name);
    return cJSON_IsString(value) ? value->valuestring : NULL;
}

static unsigned int ReadU32(const unsigned char *data, size_t offset)
{
    return (unsigned int)data[offset] | ((unsigned int)data[offset + 1] << 8)
         | ((unsigned int)data[offset + 2] << 16) | ((unsigned int)data[offset + 3] << 24);
}

static unsigned short ReadU16(const unsigned char *data, size_t offset)
{
    return (unsigned short)(data[offset] | (data[offset + 1] << 8));
}

static float ReadF32(const unsigned char *data, size_t offset)
{
    float value;
    memcpy(&value, data + offset, sizeof(value));
    return value;
}

static const unsigned char *AccessorData(cJSON *json, const unsigned char *bin, size_t binSize,
                                         int accessorIndex, int *count, int *componentType, int *stride,
                                         int *typeComponents)
{
    cJSON *accessors = cJSON_GetObjectItem(json, "accessors");
    cJSON *views = cJSON_GetObjectItem(json, "bufferViews");
    cJSON *accessor = cJSON_GetArrayItem(accessors, accessorIndex);
    cJSON *view;
    const char *type;
    int viewIndex;
    int componentSize;
    int components;
    size_t offset;
    if (!accessor) return NULL;
    viewIndex = JsonInt(accessor, "bufferView", -1);
    view = cJSON_GetArrayItem(views, viewIndex);
    type = JsonString(accessor, "type");
    if (!view || !type) return NULL;
    components = strcmp(type, "VEC2") == 0 ? 2 : strcmp(type, "VEC3") == 0 ? 3 : 1;
    *componentType = JsonInt(accessor, "componentType", 0);
    componentSize = *componentType == 5126 || *componentType == 5125 ? 4
                  : *componentType == 5123 ? 2 : 1;
    offset = (size_t)JsonInt(view, "byteOffset", 0) + (size_t)JsonInt(accessor, "byteOffset", 0);
    *count = JsonInt(accessor, "count", 0);
    *stride = JsonInt(view, "byteStride", components * componentSize);
    *typeComponents = components;
    if (offset >= binSize || *count <= 0 || offset + (size_t)(*count - 1) * *stride + components * componentSize > binSize)
        return NULL;
    return bin + offset;
}

static bool LoadTexture(const char *root, const char *uri, struct Map3DPrimitive *primitive)
{
    const char *name = strrchr(uri, '/');
    char filename[160];
    char *path;
    unsigned char *data;
    size_t dataSize;
    int width;
    int height;
    int i;
    size_t length;
    name = name ? name + 1 : uri;
    SDL_snprintf(filename, sizeof(filename), "%s", name);
    length = strlen(filename);
    if (length >= 4) memcpy(filename + length - 4, ".tga", 5);
    path = JoinPath(root, "shared/textures");
    if (!path) return false;
    {
        char *fullPath = JoinPath(path, filename);
        free(path);
        path = fullPath;
    }
    if (!path) return false;
    data = ReadFile(path, &dataSize);
    free(path);
    if (!data || dataSize < 18 || data[2] != 2 || data[16] != 32 || !(data[17] & 0x20)) {
        free(data);
        return false;
    }
    width = ReadU16(data, 12);
    height = ReadU16(data, 14);
    if (width <= 0 || height <= 0 || 18u + (size_t)width * height * 4u > dataSize) {
        free(data);
        return false;
    }
    primitive->texturePixels = malloc(sizeof(*primitive->texturePixels) * width * height);
    if (!primitive->texturePixels) { free(data); return false; }
    primitive->textureWidth = width;
    primitive->textureHeight = height;
    for (i = 0; i < width * height; i++)
    {
        const unsigned char *pixel = data + 18 + i * 4;
        primitive->texturePixels[i] = ((Uint32)pixel[3] << 24) | ((Uint32)pixel[2] << 16)
                                    | ((Uint32)pixel[1] << 8) | pixel[0];
    }
    free(data);
    return true;
}

static bool LoadGlb(const char *root, struct Map3DAsset *asset)
{
    size_t fileSize;
    unsigned char *fileData = ReadFile(asset->path, &fileSize);
    unsigned int jsonLength;
    unsigned int binLength;
    size_t binOffset;
    char *jsonText;
    cJSON *json;
    cJSON *mesh;
    cJSON *primitives;
    int primitiveIndex;
    if (!fileData || fileSize < 28 || memcmp(fileData, "glTF", 4) != 0) goto fail;
    jsonLength = ReadU32(fileData, 12);
    if (20u + jsonLength + 8u > fileSize) goto fail;
    jsonText = malloc(jsonLength + 1);
    if (!jsonText) goto fail;
    memcpy(jsonText, fileData + 20, jsonLength);
    jsonText[jsonLength] = 0;
    json = cJSON_Parse(jsonText);
    free(jsonText);
    if (!json) goto fail;
    binOffset = 20u + jsonLength + 8u;
    binLength = ReadU32(fileData, 20u + jsonLength);
    if (binOffset + binLength > fileSize) { cJSON_Delete(json); goto fail; }
    mesh = cJSON_GetArrayItem(cJSON_GetObjectItem(json, "meshes"), 0);
    primitives = mesh ? cJSON_GetObjectItem(mesh, "primitives") : NULL;
    if (!primitives) { cJSON_Delete(json); goto fail; }
    for (primitiveIndex = 0; primitiveIndex < cJSON_GetArraySize(primitives); primitiveIndex++)
    {
        cJSON *primitive = cJSON_GetArrayItem(primitives, primitiveIndex);
        cJSON *attributes = cJSON_GetObjectItem(primitive, "attributes");
        cJSON *positionAccessor = attributes ? cJSON_GetObjectItem(attributes, "POSITION") : NULL;
        cJSON *uvAccessor = attributes ? cJSON_GetObjectItem(attributes, "TEXCOORD_0") : NULL;
        cJSON *indexAccessor = cJSON_GetObjectItem(primitive, "indices");
        const unsigned char *positionData;
        const unsigned char *uvData;
        const unsigned char *indexData;
        int positionCount, uvCount = 0, indexCount, positionType, uvType = 0, indexType;
        int positionStride, uvStride = 0, indexStride, positionComponents, uvComponents = 0, indexComponents;
        int baseVertex, i, materialIndex;
        float *positions;
        float *uvs;
        int *indices;
        if (!cJSON_IsNumber(positionAccessor) || !cJSON_IsNumber(indexAccessor)) continue;
        positionData = AccessorData(json, fileData + binOffset, binLength, positionAccessor->valueint,
                                    &positionCount, &positionType, &positionStride, &positionComponents);
        indexData = AccessorData(json, fileData + binOffset, binLength, indexAccessor->valueint,
                                 &indexCount, &indexType, &indexStride, &indexComponents);
        uvData = cJSON_IsNumber(uvAccessor) ? AccessorData(json, fileData + binOffset, binLength, uvAccessor->valueint,
                                 &uvCount, &uvType, &uvStride, &uvComponents) : NULL;
        if (uvData && (uvType != 5126 || uvComponents < 2))
            uvData = NULL;
        if (!positionData || !indexData || positionType != 5126 || positionComponents != 3
         || (indexType != 5123 && indexType != 5125) || indexComponents != 1
         || JsonInt(primitive, "mode", 4) != 4
         || asset->primitiveCount >= MAP_3D_MAX_PRIMITIVES
         || asset->vertexCount + positionCount > MAP_3D_MAX_ASSET_VERTICES
         || asset->indexCount + indexCount > MAP_3D_MAX_ASSET_INDICES) goto load_fail;
        for (i = 0; i < indexCount; i++)
        {
            unsigned int index = indexType == 5123
                               ? ReadU16(indexData, i * indexStride)
                               : ReadU32(indexData, i * indexStride);
            if (index >= (unsigned int)positionCount)
                goto load_fail;
        }
        positions = realloc(asset->positions,
                            sizeof(*asset->positions) * (asset->vertexCount + positionCount) * 3);
        if (!positions) goto load_fail;
        asset->positions = positions;
        uvs = realloc(asset->uvs,
                      sizeof(*asset->uvs) * (asset->vertexCount + positionCount) * 2);
        if (!uvs) goto load_fail;
        asset->uvs = uvs;
        indices = realloc(asset->indices,
                          sizeof(*asset->indices) * (asset->indexCount + indexCount));
        if (!indices) goto load_fail;
        asset->indices = indices;
        baseVertex = asset->vertexCount;
        for (i = 0; i < positionCount; i++)
        {
            asset->positions[(baseVertex + i) * 3] = ReadF32(positionData, i * positionStride);
            asset->positions[(baseVertex + i) * 3 + 1] = ReadF32(positionData, i * positionStride + 4);
            asset->positions[(baseVertex + i) * 3 + 2] = ReadF32(positionData, i * positionStride + 8);
            asset->uvs[(baseVertex + i) * 2] = uvData && i < uvCount ? ReadF32(uvData, i * uvStride) : 0.0f;
            asset->uvs[(baseVertex + i) * 2 + 1] = uvData && i < uvCount ? ReadF32(uvData, i * uvStride + 4) : 0.0f;
        }
        for (i = 0; i < indexCount; i++)
            asset->indices[asset->indexCount + i] = baseVertex + (indexType == 5123
                ? ReadU16(indexData, i * indexStride) : (int)ReadU32(indexData, i * indexStride));
        memset(&asset->primitives[asset->primitiveCount], 0, sizeof(asset->primitives[asset->primitiveCount]));
        asset->primitives[asset->primitiveCount].firstIndex = asset->indexCount;
        asset->primitives[asset->primitiveCount].indexCount = indexCount;
        asset->primitives[asset->primitiveCount].alphaCutoff = 0.5f;
        asset->primitives[asset->primitiveCount].colorFactorR = 255;
        asset->primitives[asset->primitiveCount].colorFactorG = 255;
        asset->primitives[asset->primitiveCount].colorFactorB = 255;
        asset->primitives[asset->primitiveCount].colorFactorA = 255;
        materialIndex = JsonInt(primitive, "material", -1);
        if (materialIndex >= 0)
        {
            cJSON *material = cJSON_GetArrayItem(cJSON_GetObjectItem(json, "materials"), materialIndex);
            cJSON *pbr = material ? cJSON_GetObjectItem(material, "pbrMetallicRoughness") : NULL;
            cJSON *baseColor = pbr ? cJSON_GetObjectItem(pbr, "baseColorTexture") : NULL;
            cJSON *baseColorFactor = pbr ? cJSON_GetObjectItem(pbr, "baseColorFactor") : NULL;
            int textureIndex = baseColor ? JsonInt(baseColor, "index", -1) : -1;
            cJSON *texture = cJSON_GetArrayItem(cJSON_GetObjectItem(json, "textures"), textureIndex);
            int imageIndex = texture ? JsonInt(texture, "source", -1) : -1;
            cJSON *image = cJSON_GetArrayItem(cJSON_GetObjectItem(json, "images"), imageIndex);
            const char *uri = image ? JsonString(image, "uri") : NULL;
            const char *alphaMode = material ? JsonString(material, "alphaMode") : NULL;
            cJSON *alphaCutoff = material ? cJSON_GetObjectItem(material, "alphaCutoff") : NULL;
            asset->primitives[asset->primitiveCount].alphaBlend = alphaMode && strcmp(alphaMode, "BLEND") == 0;
            if (cJSON_IsNumber(alphaCutoff))
                asset->primitives[asset->primitiveCount].alphaCutoff = (float)alphaCutoff->valuedouble;
            if (cJSON_IsArray(baseColorFactor) && cJSON_GetArraySize(baseColorFactor) >= 4)
            {
                struct Map3DPrimitive *map3DPrimitive = &asset->primitives[asset->primitiveCount];
                int factorIndex;
                for (factorIndex = 0; factorIndex < 4; factorIndex++)
                {
                    cJSON *factor = cJSON_GetArrayItem(baseColorFactor, factorIndex);
                    double value = cJSON_IsNumber(factor) ? factor->valuedouble : 1.0;
                    Uint8 converted;
                    if (value < 0.0) value = 0.0;
                    if (value > 1.0) value = 1.0;
                    converted = (Uint8)(value * 255.0 + 0.5);
                    if (factorIndex == 0) map3DPrimitive->colorFactorR = converted;
                    else if (factorIndex == 1) map3DPrimitive->colorFactorG = converted;
                    else if (factorIndex == 2) map3DPrimitive->colorFactorB = converted;
                    else map3DPrimitive->colorFactorA = converted;
                }
            }
            if (uri) LoadTexture(root, uri, &asset->primitives[asset->primitiveCount]);
        }
        asset->vertexCount += positionCount;
        asset->indexCount += indexCount;
        asset->primitiveCount++;
    }
    cJSON_Delete(json);
    free(fileData);
    return asset->primitiveCount > 0;
load_fail:
    cJSON_Delete(json);
fail:
    free(fileData);
    return false;
}

static int LoadAsset(const char *root, const char *relativePath)
{
    char *path;
    int i;
    struct Map3DAsset *asset;
    if (!relativePath) return -1;
    path = JoinPath(root, relativePath);
    if (!path) return -1;
    for (i = 0; i < sAssetCount; i++)
    {
        if (strcmp(sAssets[i].path, path) == 0)
        {
            free(path);
            return i;
        }
    }
    if (sAssetCount >= MAP_3D_MAX_ASSETS)
    {
        free(path);
        return -1;
    }
    asset = &sAssets[sAssetCount];
    memset(asset, 0, sizeof(*asset));
    asset->path = path;
    if (!LoadGlb(root, asset)) {
        fprintf(stderr, "Failed to load 3D map asset: %s (%s)\n",
                asset->path, SDL_GetError());
        for (i = 0; i < asset->primitiveCount; i++)
            free(asset->primitives[i].texturePixels);
        free(asset->path); free(asset->positions); free(asset->uvs); free(asset->indices);
        memset(asset, 0, sizeof(*asset));
        return -1;
    }
    return sAssetCount++;
}

static bool AddInstance(int assetIndex, float x, float y, float z,
                        float rx, float ry, float rz, float sx, float sy, float sz)
{
    struct Map3DInstance *instance;
    if (assetIndex < 0 || sInstanceCount >= MAP_3D_MAX_INSTANCES) return false;
    instance = &sInstances[sInstanceCount++];
    instance->assetIndex = assetIndex;
    instance->x = x; instance->y = y; instance->z = z;
    instance->rotationX = rx; instance->rotationY = ry; instance->rotationZ = rz;
    instance->scaleX = sx; instance->scaleY = sy; instance->scaleZ = sz;
    rx *= (float)M_PI / 180.0f;
    ry *= (float)M_PI / 180.0f;
    rz *= (float)M_PI / 180.0f;
    instance->sinX = sinf(rx); instance->cosX = cosf(rx);
    instance->sinY = sinf(ry); instance->cosY = cosf(ry);
    instance->sinZ = sinf(rz); instance->cosZ = cosf(rz);
    return true;
}

static bool AddMapScene(const char *root, const struct MapScene *scene,
                        float worldOffsetX, float worldOffsetZ)
{
    u16 i;
    int residentSlot;
    if (!scene)
        return false;
    residentSlot = ResidentSceneSlot(scene);
    if (residentSlot >= 0 && sResidentScenes[residentSlot])
        return true;
    for (i = 0; i < scene->batchCount; i++)
    {
        const struct MapSceneBatch *batch = &sMapSceneBatches[scene->batchStart + i];
        const char *path = GetMap3DAssetPath(batch->assetIndex);
        int assetIndex = LoadAsset(root, path);
        if (assetIndex < 0)
            return false;
        if (!AddInstance(assetIndex,
                         scene->worldX + worldOffsetX, scene->worldY,
                         scene->worldZ + worldOffsetZ,
                          0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f))
            return false;
        sInstances[sInstanceCount - 1].runtimeInstanceId = batch->runtimeInstanceId;
        sInstances[sInstanceCount - 1].renderLayer = batch->renderLayer;
    }
    if (residentSlot >= 0)
        sResidentScenes[residentSlot] = true;
    return true;
}

static int CompareInstancesByLayer(const void *leftValue, const void *rightValue)
{
    const struct Map3DInstance *left = leftValue;
    const struct Map3DInstance *right = rightValue;
    if (left->renderLayer != right->renderLayer)
        return left->renderLayer < right->renderLayer ? 1 : -1;
    if (left->runtimeInstanceId != right->runtimeInstanceId)
        return left->runtimeInstanceId > right->runtimeInstanceId ? 1 : -1;
    return left->assetIndex - right->assetIndex;
}

static bool IsMap3DResident(u16 group, u16 num)
{
    const struct MapScene *scene = GetMapScene(group, num);
    int slot;
    if (!scene)
        return false;
    slot = ResidentSceneSlot(scene);
    return slot >= 0 && sResidentScenes[slot];
}

static bool AddMap3DNeighborhood(const char *root, u16 group, u16 num,
                                 int remainingDepth, float worldOffsetX,
                                 float worldOffsetZ)
{
    const struct MapHeader *header;
    const struct MapHeader *connectedHeader;
    const struct MapScene *scene = GetMapScene(group, num);
    int i;
    if (!scene)
        return true;
    if (IsMap3DResident(group, num))
        return true;
    if (!AddMapScene(root, scene, worldOffsetX, worldOffsetZ))
        return false;
    if (remainingDepth <= 0)
        return true;
    header = GetMapHeader(group, num);
    if (!header || !header->connections)
        return true;
    for (i = 0; i < header->connections->count; i++)
    {
        const struct MapConnection *connection = &header->connections->connections[i];
        float connectedOffsetX = worldOffsetX;
        float connectedOffsetZ = worldOffsetZ;
        connectedHeader = GetMapHeader((u16)connection->mapGroup,
                                        (u16)connection->mapNum);
        if (!connectedHeader || !connectedHeader->mapLayout)
            continue;
        switch (connection->direction)
        {
        case CONNECTION_SOUTH:
            connectedOffsetX += (float)connection->offset;
            connectedOffsetZ += (float)header->mapLayout->height;
            break;
        case CONNECTION_NORTH:
            connectedOffsetX += (float)connection->offset;
            connectedOffsetZ -= (float)connectedHeader->mapLayout->height;
            break;
        case CONNECTION_WEST:
            connectedOffsetX -= (float)connectedHeader->mapLayout->width;
            connectedOffsetZ += (float)connection->offset;
            break;
        case CONNECTION_EAST:
            connectedOffsetX += (float)header->mapLayout->width;
            connectedOffsetZ += (float)connection->offset;
            break;
        default:
            continue;
        }
        if (!AddMap3DNeighborhood(root, (u16)connection->mapGroup,
                                  (u16)connection->mapNum,
                                  remainingDepth - 1, connectedOffsetX,
                                  connectedOffsetZ))
            return false;
    }
    return true;
}

void Map3DRenderer_Shutdown(void)
{
    ClearAssetCache();
    sInstanceCount = 0;
    sLoadedGroup = -1;
    sLoadedNum = -1;
    sActive = false;
    free(sProjectedVertices);
    sProjectedVertices = NULL;
    free(sProjectedDepths);
    sProjectedDepths = NULL;
    sProjectedCapacity = 0;
    free(sColorBuffer);
    sColorBuffer = NULL;
    free(sOcclusionColorBuffer);
    sOcclusionColorBuffer = NULL;
    free(sOcclusionDepthBuffer);
    sOcclusionDepthBuffer = NULL;
    free(sDepthBuffer);
    sDepthBuffer = NULL;
    free(sInstanceOwnerBuffer);
    sInstanceOwnerBuffer = NULL;
    free(sPlayerOcclusionBuffer);
    sPlayerOcclusionBuffer = NULL;
    SDL_DestroyTexture(sSceneTexture);
    sSceneTexture = NULL;
    SDL_DestroyTexture(sPlayerOcclusionTexture);
    sPlayerOcclusionTexture = NULL;
    sSceneRenderer = NULL;
    free(sRuntimeRoot);
    sRuntimeRoot = NULL;
    sSceneDirty = true;
    sSceneAnchorValid = false;
    sLastSourceValid = false;
    memset(sResidentScenes, 0, sizeof(sResidentScenes));
}

void Map3DRenderer_OnMapLoaded(unsigned short mapGroup, unsigned short mapNum)
{
    SDL_AtomicSet(&sPendingMap, ((int)mapGroup << 16) | mapNum);
}

void Map3DRenderer_AdjustPitch(int wheelSteps)
{
    float pitch;
    if (wheelSteps == 0)
        return;
    pitch = sPitchDegrees + wheelSteps * MAP_3D_PITCH_STEP;
    if (pitch < MAP_3D_MIN_PITCH)
        pitch = MAP_3D_MIN_PITCH;
    if (pitch > MAP_3D_MAX_PITCH)
        pitch = MAP_3D_MAX_PITCH;
    if (pitch != sPitchDegrees)
    {
        sPitchDegrees = pitch;
        sSceneDirty = true;
    }
}

bool Map3DRenderer_SyncMap(void)
{
    int packedMap = SDL_AtomicGet(&sPendingMap);
    u16 group;
    u16 num;
    const char *root;
    if (packedMap < 0) { sActive = false; return false; }
    group = (u16)((unsigned int)packedMap >> 16);
    num = (u16)(packedMap & 0xFFFF);
    if (!GetMapScene(group, num))
    {
        if (sLoadedGroup != (s16)group || sLoadedNum != (s16)num)
            Map3DRenderer_Shutdown();
        sLoadedGroup = (s16)group;
        sLoadedNum = (s16)num;
        sActive = false;
        return false;
    }
    if (sLoadedGroup == group && sLoadedNum == num) { sActive = sInstanceCount > 0; return sActive; }
    /* Rebuild the neighborhood with the new map as its coordinate origin.
     * Keeping a resident set across a connection would retain offsets rooted
     * at the previous map and place the connected scenes in the wrong frame. */
    /* The catalog can contain hundreds of unique GLBs while the resident
     * connected maps use only a few. Drop stale parsed assets before the fixed
     * cache fills up after repeated seam crossings. */
    if (sAssetCount >= MAP_3D_MAX_ASSETS / 2)
        ClearAssetCache();
    ClearSceneInstances();
    root = GetRuntimeRoot();
    if (!root)
    {
        sLoadedGroup = group;
        sLoadedNum = num;
        sActive = false;
        return false;
    }
    /* Depth two means every direct connection is loaded together with its own
     * direct connections. Crossing the first seam therefore needs no disk I/O
     * or scene rasterization, while the resident set still follows MapHeader. */
    if (!AddMap3DNeighborhood(root, group, num, 2, 0.0f, 0.0f))
    {
        ClearSceneInstances();
        sLoadedGroup = group;
        sLoadedNum = num;
        sActive = false;
        return false;
    }
    qsort(sInstances, sInstanceCount, sizeof(*sInstances), CompareInstancesByLayer);
    sLoadedGroup = group;
    sLoadedNum = num;
    sActive = sInstanceCount > 0;
    sSceneDirty = true;
    return sActive;
}

static void RotatePoint(float *x, float *y, float *z, const struct Map3DInstance *instance)
{
    float a, b;
    a = *y * instance->cosX - *z * instance->sinX;
    b = *y * instance->sinX + *z * instance->cosX; *y = a; *z = b;
    a = *x * instance->cosY + *z * instance->sinY;
    b = -*x * instance->sinY + *z * instance->cosY; *x = a; *z = b;
    a = *x * instance->cosZ - *y * instance->sinZ;
    b = *x * instance->sinZ + *y * instance->cosZ; *x = a; *y = b;
}

static float Edge(float ax, float ay, float bx, float by, float px, float py)
{
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

static Uint32 SampleTexture(const struct Map3DPrimitive *primitive, float u, float v)
{
    int x;
    int y;
    Uint32 source;
    if (!primitive->texturePixels || primitive->textureWidth <= 0 || primitive->textureHeight <= 0)
        source = 0xFFFFFFFF;
    else
    {
        u -= floorf(u);
        v -= floorf(v);
        x = (int)(u * primitive->textureWidth);
        y = (int)(v * primitive->textureHeight);
        if (x >= primitive->textureWidth) x = primitive->textureWidth - 1;
        if (y >= primitive->textureHeight) y = primitive->textureHeight - 1;
        source = primitive->texturePixels[y * primitive->textureWidth + x];
    }
    return ((((source >> 24) & 0xFF) * primitive->colorFactorA / 255) << 24)
         | ((((source >> 16) & 0xFF) * primitive->colorFactorR / 255) << 16)
         | ((((source >> 8) & 0xFF) * primitive->colorFactorG / 255) << 8)
         | ((source & 0xFF) * primitive->colorFactorB / 255);
}

static Uint32 BlendPixel(Uint32 destination, Uint32 source)
{
    Uint32 sourceAlpha = source >> 24;
    Uint32 inverseAlpha = 255 - sourceAlpha;
    Uint32 destinationAlpha = destination >> 24;
    Uint32 outputAlpha = sourceAlpha + destinationAlpha * inverseAlpha / 255;
    Uint32 red;
    Uint32 green;
    Uint32 blue;
    if (sourceAlpha == 255 || destinationAlpha == 0)
        return source;
    if (outputAlpha == 0)
        return 0;
    red = (((source >> 16) & 0xFF) * sourceAlpha
         + ((destination >> 16) & 0xFF) * destinationAlpha * inverseAlpha / 255) / outputAlpha;
    green = (((source >> 8) & 0xFF) * sourceAlpha
           + ((destination >> 8) & 0xFF) * destinationAlpha * inverseAlpha / 255) / outputAlpha;
    blue = ((source & 0xFF) * sourceAlpha
          + (destination & 0xFF) * destinationAlpha * inverseAlpha / 255) / outputAlpha;
    return (outputAlpha << 24) | (red << 16) | (green << 8) | blue;
}

// SDL_RenderGeometry has no depth buffer. Rasterize at the native game size so
// the same occlusion and texture-repeat rules are used on desktop and Android.
static void RasterizeTriangle(const struct Map3DPrimitive *primitive,
                              const SDL_Vertex *a, const SDL_Vertex *b, const SDL_Vertex *c,
                              float depthA, float depthB, float depthC, bool depthWrite,
                              u16 ownerInstanceIndex)
{
    float area = Edge(a->position.x, a->position.y, b->position.x, b->position.y,
                      c->position.x, c->position.y);
    int minX;
    int maxX;
    int minY;
    int maxY;
    int x;
    int y;
    if (fabsf(area) < 0.0001f)
        return;
    minX = (int)floorf(fminf(a->position.x, fminf(b->position.x, c->position.x)));
    maxX = (int)ceilf(fmaxf(a->position.x, fmaxf(b->position.x, c->position.x)));
    minY = (int)floorf(fminf(a->position.y, fminf(b->position.y, c->position.y)));
    maxY = (int)ceilf(fmaxf(a->position.y, fmaxf(b->position.y, c->position.y)));
    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= MAP_3D_CACHE_WIDTH) maxX = MAP_3D_CACHE_WIDTH - 1;
    if (maxY >= MAP_3D_CACHE_HEIGHT) maxY = MAP_3D_CACHE_HEIGHT - 1;
    for (y = minY; y <= maxY; y++)
    {
        for (x = minX; x <= maxX; x++)
        {
            float sampleX = x + 0.5f;
            float sampleY = y + 0.5f;
            float weightA = Edge(b->position.x, b->position.y, c->position.x, c->position.y, sampleX, sampleY) / area;
            float weightB = Edge(c->position.x, c->position.y, a->position.x, a->position.y, sampleX, sampleY) / area;
            float weightC = 1.0f - weightA - weightB;
            float depth;
            float u;
            float v;
            Uint32 source;
            Uint32 alpha;
            int pixelIndex;
            bool sceneVisible;
            if (weightA < 0.0f || weightB < 0.0f || weightC < 0.0f)
                continue;
            depth = weightA * depthA + weightB * depthB + weightC * depthC;
            pixelIndex = y * MAP_3D_CACHE_WIDTH + x;
            sceneVisible = depth > sDepthBuffer[pixelIndex];
            if (!sceneVisible && !depthWrite)
                continue;
            u = weightA * a->tex_coord.x + weightB * b->tex_coord.x + weightC * c->tex_coord.x;
            v = weightA * a->tex_coord.y + weightB * b->tex_coord.y + weightC * c->tex_coord.y;
            source = SampleTexture(primitive, u, v);
            alpha = source >> 24;
            if (alpha == 0 || (!primitive->alphaBlend && alpha < (Uint32)(primitive->alphaCutoff * 255.0f)))
                continue;
            if (!primitive->alphaBlend)
                source |= 0xFF000000;
            if (depthWrite)
            {
                if (sInstanceOwnerBuffer[pixelIndex] == 0xFFFF
                 || sInstances[ownerInstanceIndex].renderLayer
                    > sInstances[sInstanceOwnerBuffer[pixelIndex]].renderLayer
                 || (sInstances[ownerInstanceIndex].renderLayer
                     == sInstances[sInstanceOwnerBuffer[pixelIndex]].renderLayer
                     && depth > sOcclusionDepthBuffer[pixelIndex]))
                {
                    sOcclusionDepthBuffer[pixelIndex] = depth;
                    sOcclusionColorBuffer[pixelIndex] = source;
                    sInstanceOwnerBuffer[pixelIndex] = ownerInstanceIndex;
                }
            }
            if (!sceneVisible)
                continue;
            sColorBuffer[pixelIndex] = primitive->alphaBlend
                ? BlendPixel(sColorBuffer[pixelIndex], source) : source;
            if (depthWrite)
                sDepthBuffer[pixelIndex] = depth;
        }
    }
}

static bool PrepareFrameBuffers(SDL_Renderer *renderer, int projectedCapacity)
{
    int pixelCount = MAP_3D_CACHE_WIDTH * MAP_3D_CACHE_HEIGHT;
    if (projectedCapacity > sProjectedCapacity)
    {
        SDL_Vertex *vertices = realloc(sProjectedVertices,
                                       sizeof(*sProjectedVertices) * projectedCapacity);
        float *depths;
        if (!vertices)
            return false;
        sProjectedVertices = vertices;
        depths = realloc(sProjectedDepths, sizeof(*sProjectedDepths) * projectedCapacity);
        if (!depths)
            return false;
        sProjectedDepths = depths;
        sProjectedCapacity = projectedCapacity;
    }
    if (!sColorBuffer)
        sColorBuffer = malloc(sizeof(*sColorBuffer) * pixelCount);
    if (!sOcclusionColorBuffer)
        sOcclusionColorBuffer = malloc(sizeof(*sOcclusionColorBuffer) * pixelCount);
    if (!sOcclusionDepthBuffer)
        sOcclusionDepthBuffer = malloc(sizeof(*sOcclusionDepthBuffer) * pixelCount);
    if (!sDepthBuffer)
        sDepthBuffer = malloc(sizeof(*sDepthBuffer) * pixelCount);
    if (!sInstanceOwnerBuffer)
        sInstanceOwnerBuffer = malloc(sizeof(*sInstanceOwnerBuffer) * pixelCount);
    if (!sPlayerOcclusionBuffer)
        sPlayerOcclusionBuffer = malloc(sizeof(*sPlayerOcclusionBuffer)
                                      * DISPLAY_WIDTH * DISPLAY_HEIGHT);
    if (sSceneRenderer != renderer)
    {
        SDL_DestroyTexture(sSceneTexture);
        SDL_DestroyTexture(sPlayerOcclusionTexture);
        sSceneTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                          SDL_TEXTUREACCESS_STREAMING,
                                          MAP_3D_CACHE_WIDTH, MAP_3D_CACHE_HEIGHT);
        sPlayerOcclusionTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                                    SDL_TEXTUREACCESS_STREAMING,
                                                    DISPLAY_WIDTH, DISPLAY_HEIGHT);
        sSceneRenderer = renderer;
        sSceneDirty = true;
        if (sSceneTexture)
            SDL_SetTextureBlendMode(sSceneTexture, SDL_BLENDMODE_BLEND);
        if (sPlayerOcclusionTexture)
            SDL_SetTextureBlendMode(sPlayerOcclusionTexture, SDL_BLENDMODE_BLEND);
    }
    return sProjectedVertices && sProjectedDepths && sColorBuffer
        && sOcclusionColorBuffer && sOcclusionDepthBuffer && sDepthBuffer && sInstanceOwnerBuffer
        && sPlayerOcclusionBuffer && sSceneTexture && sPlayerOcclusionTexture;
}

static void CalculateSourceRect(SDL_Rect *source, float targetX, float targetZ,
                                float targetGroundY, float cosine)
{
    source->x = (int)(MAP_3D_CACHE_WIDTH * 0.5f - DISPLAY_WIDTH * 0.5f
              + (targetX - sSceneAnchorX) * MAP_3D_PIXELS_PER_TILE);
    /* The GBA tilemap scrolls one screen pixel per camera pixel. Keep the 3D
     * ground plane on that motion; pitch affects height and depth order only. */
    source->y = (int)(MAP_3D_CACHE_HEIGHT * 0.5f - DISPLAY_HEIGHT * 0.5f
              + (targetZ - sSceneAnchorZ) * MAP_3D_PIXELS_PER_TILE
              - cosine * targetGroundY * MAP_3D_PIXELS_PER_TILE);
    source->w = DISPLAY_WIDTH;
    source->h = DISPLAY_HEIGHT;
}

void Map3DRenderer_Render(SDL_Renderer *renderer, const SDL_Rect *viewport)
{
    SDL_Vertex *vertices;
    float targetX, targetZ, targetGroundY, scale;
    float sine = sinf(sPitchDegrees * (float)M_PI / 180.0f);
    float cosine = cosf(sPitchDegrees * (float)M_PI / 180.0f);
    const struct MapScene *scene;
    int instanceIndex;
    int pixelIndex;
    int projectedCapacity = 0;
    SDL_Rect source;
    if (!sActive || !renderer || !viewport || gSaveBlock1Ptr == NULL
     || sLoadedGroup < 0 || sLoadedNum < 0) return;
    scene = GetMapScene((u16)sLoadedGroup, (u16)sLoadedNum);
    if (!scene) return;
    for (instanceIndex = 0; instanceIndex < sInstanceCount; instanceIndex++)
    {
        int vertexCount = sAssets[sInstances[instanceIndex].assetIndex].vertexCount;
        if (vertexCount > projectedCapacity)
            projectedCapacity = vertexCount;
    }
    if (projectedCapacity <= 0 || !PrepareFrameBuffers(renderer, projectedCapacity)) return;
    vertices = sProjectedVertices;
    /* The GBA map camera is a 16-pixel grid.  Keep the visual layer on that
     * same scale; deriving this from a separate viewport size makes every
     * transition slowly drift away from the collision grid. */
    scale = MAP_3D_PIXELS_PER_TILE;
    targetX = scene->worldX
            + ContinuousTilePosition(gSaveBlock1Ptr->pos.x, gFieldCamera.x) + 0.5f;
    targetZ = scene->worldZ
            + ContinuousTilePosition(gSaveBlock1Ptr->pos.y, gFieldCamera.y) + 0.5f;
    targetGroundY = scene->worldY + scene->groundHeight;
    if (!sSceneAnchorValid)
    {
        sSceneAnchorX = targetX;
        sSceneAnchorZ = targetZ;
        sSceneAnchorValid = true;
        sSceneDirty = true;
    }
    CalculateSourceRect(&source, targetX, targetZ, targetGroundY, cosine);
    if (source.x < 0 || source.y < 0
     || source.x + source.w > MAP_3D_CACHE_WIDTH
     || source.y + source.h > MAP_3D_CACHE_HEIGHT)
    {
        /* Recenter the existing scene before SDL can clip and stretch an
         * out-of-bounds source rectangle. No GLB or texture is reloaded. */
        sSceneAnchorX = targetX;
        sSceneAnchorZ = targetZ;
        sSceneDirty = true;
    }
    if (sSceneDirty)
    {
        memset(sColorBuffer, 0, sizeof(*sColorBuffer) * MAP_3D_CACHE_WIDTH * MAP_3D_CACHE_HEIGHT);
        memset(sOcclusionColorBuffer, 0,
               sizeof(*sOcclusionColorBuffer) * MAP_3D_CACHE_WIDTH * MAP_3D_CACHE_HEIGHT);
        for (pixelIndex = 0; pixelIndex < MAP_3D_CACHE_WIDTH * MAP_3D_CACHE_HEIGHT; pixelIndex++)
        {
            sDepthBuffer[pixelIndex] = -1000000.0f;
            sOcclusionDepthBuffer[pixelIndex] = -1000000.0f;
            sInstanceOwnerBuffer[pixelIndex] = 0xFFFF;
        }
        int pass;
        /* Blend materials must never contribute to the opaque depth surface.
         * A transparent texel otherwise hides every later terrain/object
         * sample, which appears as bright, broken strips in the map layer. */
        for (pass = 0; pass < 2; pass++)
        {
            for (instanceIndex = 0; instanceIndex < sInstanceCount; instanceIndex++)
            {
                int drawIndex = pass == 1 ? sInstanceCount - 1 - instanceIndex : instanceIndex;
                struct Map3DInstance *instance = &sInstances[drawIndex];
                struct Map3DAsset *asset = &sAssets[instance->assetIndex];
                int vertexIndex, primitiveIndex;
                for (vertexIndex = 0; vertexIndex < asset->vertexCount; vertexIndex++)
                {
                    float x = asset->positions[vertexIndex * 3] * instance->scaleX;
                    float y = asset->positions[vertexIndex * 3 + 1] * instance->scaleY;
                    float z = asset->positions[vertexIndex * 3 + 2] * instance->scaleZ;
                    float viewY;
                    RotatePoint(&x, &y, &z, instance);
                    x += instance->x; y += instance->y; z += instance->z;
                    /* Preserve the GBA map's top-down ground-plane scale so model
                     * anchors and footprints cannot drift against their tiles. */
                    viewY = cosine * (y - 0.9f) - (z - sSceneAnchorZ);
                    vertices[vertexIndex].position.x = MAP_3D_CACHE_WIDTH * 0.5f + (x - sSceneAnchorX) * scale;
                    vertices[vertexIndex].position.y = MAP_3D_CACHE_HEIGHT * 0.5f - viewY * scale;
                    sProjectedDepths[vertexIndex] = sine * (y - 0.9f) + cosine * (z - sSceneAnchorZ);
                    vertices[vertexIndex].color.r = 255; vertices[vertexIndex].color.g = 255;
                    vertices[vertexIndex].color.b = 255; vertices[vertexIndex].color.a = 255;
                    vertices[vertexIndex].tex_coord.x = asset->uvs[vertexIndex * 2];
                    vertices[vertexIndex].tex_coord.y = asset->uvs[vertexIndex * 2 + 1];
                }
                for (primitiveIndex = 0; primitiveIndex < asset->primitiveCount; primitiveIndex++)
                {
                    struct Map3DPrimitive *primitive = &asset->primitives[primitiveIndex];
                    int triangleIndex;
                    if ((pass == 1) != primitive->alphaBlend)
                        continue;
                    for (triangleIndex = 0; triangleIndex + 2 < primitive->indexCount; triangleIndex += 3)
                    {
                        int a = asset->indices[primitive->firstIndex + triangleIndex];
                        int b = asset->indices[primitive->firstIndex + triangleIndex + 1];
                        int c = asset->indices[primitive->firstIndex + triangleIndex + 2];
                        RasterizeTriangle(primitive, &vertices[a], &vertices[b], &vertices[c],
                                          sProjectedDepths[a], sProjectedDepths[b], sProjectedDepths[c],
                                          !primitive->alphaBlend, (u16)drawIndex);
                    }
                }
            }
        }
        SDL_UpdateTexture(sSceneTexture, NULL, sColorBuffer,
                          MAP_3D_CACHE_WIDTH * sizeof(*sColorBuffer));
        sSceneDirty = false;
    }
    CalculateSourceRect(&source, targetX, targetZ, targetGroundY, cosine);
    sLastSource = source;
    sLastSourceValid = true;
    SDL_RenderCopy(renderer, sSceneTexture, &source, viewport);
}

void Map3DRenderer_RenderObjectOcclusion(SDL_Renderer *renderer, const SDL_Rect *viewport,
                                        const unsigned char *objectMask)
{
    bool8 objectOccludes[OBJECT_EVENTS_COUNT][MAP_3D_MAX_INSTANCES];
    u8 objectEventId;
    int x;
    int y;
    if (!sActive || !renderer || !viewport || !objectMask || !sLastSourceValid
     || !sPlayerOcclusionTexture)
        return;
    memset(objectOccludes, 0, sizeof(objectOccludes));
    for (objectEventId = 0; objectEventId < OBJECT_EVENTS_COUNT; objectEventId++)
    {
        const struct ObjectEvent *objectEvent = &gObjectEvents[objectEventId];
        u16 instanceIds[MAP_3D_MAX_INSTANCES];
        u8 modes[MAP_3D_MAX_INSTANCES];
        int count;
        int entryIndex;
        int instanceIndex;
        if (!objectEvent->active)
            continue;
        count = Map3DOcclusion_Collect(objectEvent->currentCoords.x, objectEvent->currentCoords.y,
                                       instanceIds, modes, MAP_3D_MAX_INSTANCES);
        for (entryIndex = 0; entryIndex < count; entryIndex++)
        {
            if (modes[entryIndex] != 2)
                continue;
            for (instanceIndex = 0; instanceIndex < sInstanceCount; instanceIndex++)
                if (sInstances[instanceIndex].runtimeInstanceId == instanceIds[entryIndex])
                    objectOccludes[objectEventId][instanceIndex] = TRUE;
        }
    }
    for (y = 0; y < DISPLAY_HEIGHT; y++)
    {
        for (x = 0; x < DISPLAY_WIDTH; x++)
        {
            int screenIndex = y * DISPLAY_WIDTH + x;
            int sceneIndex = (sLastSource.y + y) * MAP_3D_CACHE_WIDTH
                           + sLastSource.x + x;
            u8 owner = objectMask[screenIndex];
            objectEventId = owner - 1;
            sPlayerOcclusionBuffer[screenIndex] = owner != 0
                && objectEventId < OBJECT_EVENTS_COUNT
                && sInstanceOwnerBuffer[sceneIndex] < sInstanceCount
                && objectOccludes[objectEventId][sInstanceOwnerBuffer[sceneIndex]]
                ? sOcclusionColorBuffer[sceneIndex] : 0;
        }
    }
    if (SDL_UpdateTexture(sPlayerOcclusionTexture, NULL, sPlayerOcclusionBuffer,
                          DISPLAY_WIDTH * sizeof(*sPlayerOcclusionBuffer)) == 0)
        SDL_RenderCopy(renderer, sPlayerOcclusionTexture, NULL, viewport);
}

#endif
