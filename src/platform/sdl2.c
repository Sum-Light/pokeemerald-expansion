#ifdef PLATFORM_SDL2

#include <stdbool.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>

#include <SDL2/SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#include <windows.h>
#undef TRANSPARENT
#endif

#include "gba/types.h"
#include "gba/gba.h"
#include "gba/m4a_internal.h"
#include "main.h"
#include "platform.h"
#include "platform/dma.h"
#include "platform/framedraw.h"
#include "platform/map_3d_renderer.h"
#include "platform/map_3d_collision.h"

extern void CB2_Overworld(void);
extern void CB2_OverworldBasic(void);

extern void (*gIntrTable[])(void);

static SDL_Window *sWindow;
static SDL_Renderer *sRenderer;
static SDL_Texture *sTexture;
static SDL_Texture *sOverlayTexture;
static SDL_Texture *sSpeedOverlayTexture;
static SDL_GameController *sController;
static SDL_sem *sVBlankSemaphore;
static SDL_mutex *sInputMutex;
static SDL_AudioDeviceID sAudioDevice;
static int sAudioRate;
static bool sAudioUnavailable;
static SDL_atomic_t sFramePending;
static u64 sCycleCountStart;
static SDL_atomic_t sQuitRequested;
static u16 sKeyboardKeys;
static u16 sControllerKeys;
static u16 sControllerAxisKeys;
static bool sKeyboardFocused;
static bool sInitialized;
static u32 sSpeedMultiplier = 1;
static bool sFastForwardHeld;
static bool sNoClipEnabled;
static bool sMapWarpInputActive;
static bool sMapWarpRequestPending;
static u8 sMapWarpRequestGroup;
static u8 sMapWarpRequestNum;
static char sMapWarpInput[32];
static size_t sMapWarpInputLength;
static char sBaseWindowTitle[128];
#ifdef _WIN32
static bool sMapWarpConsoleInputComplete;
static bool sWindowsSpeedCycleHeld;
static bool sWindowsSpeedDecreaseHeld;
static bool sWindowsDebugF1Held;
static bool sWindowsDebugF2Held;
#endif

#define CONTROLLER_DEAD_ZONE 16000
#define HOST_SPEED_MAX_MULTIPLIER 9
#define SPEED_OVERLAY_CELL_WIDTH 24
#define SPEED_OVERLAY_CELL_HEIGHT 12
#define SPEED_OVERLAY_CELL_COUNT 9
#define SPEED_OVERLAY_PATH "resources/ui/speed_indicator.bmp"

static void LockInputState(void)
{
    if (sInputMutex != NULL)
        SDL_LockMutex(sInputMutex);
}

static void UnlockInputState(void)
{
    if (sInputMutex != NULL)
        SDL_UnlockMutex(sInputMutex);
}

static u16 ScancodeToButton(SDL_Scancode scancode)
{
    switch (scancode)
    {
    case SDL_SCANCODE_Z:
        return A_BUTTON;
    case SDL_SCANCODE_X:
        return B_BUTTON;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
        return START_BUTTON;
    case SDL_SCANCODE_BACKSLASH:
        return SELECT_BUTTON;
    case SDL_SCANCODE_A:
        return L_BUTTON;
    case SDL_SCANCODE_S:
        return R_BUTTON;
    case SDL_SCANCODE_UP:
        return DPAD_UP;
    case SDL_SCANCODE_DOWN:
        return DPAD_DOWN;
    case SDL_SCANCODE_LEFT:
        return DPAD_LEFT;
    case SDL_SCANCODE_RIGHT:
        return DPAD_RIGHT;
    default:
        return 0;
    }
}

static u16 KeycodeToButton(SDL_Keycode keycode)
{
    switch (keycode)
    {
    case SDLK_z:         return A_BUTTON;
    case SDLK_x:         return B_BUTTON;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:  return START_BUTTON;
    case SDLK_BACKSLASH: return SELECT_BUTTON;
    case SDLK_a:         return L_BUTTON;
    case SDLK_s:         return R_BUTTON;
    case SDLK_UP:        return DPAD_UP;
    case SDLK_DOWN:      return DPAD_DOWN;
    case SDLK_LEFT:      return DPAD_LEFT;
    case SDLK_RIGHT:     return DPAD_RIGHT;
    default:             return 0;
    }
}

static bool IsSpeedCycleKey(const SDL_KeyboardEvent *event)
{
    return event->keysym.sym == SDLK_PLUS
        || event->keysym.sym == SDLK_EQUALS
        || event->keysym.sym == SDLK_KP_PLUS
        || event->keysym.scancode == SDL_SCANCODE_KP_PLUS
        || event->keysym.scancode == SDL_SCANCODE_EQUALS;
}

static bool IsSpeedDecreaseKey(const SDL_KeyboardEvent *event)
{
    return event->keysym.sym == SDLK_MINUS
        || event->keysym.sym == SDLK_KP_MINUS
        || event->keysym.scancode == SDL_SCANCODE_MINUS
        || event->keysym.scancode == SDL_SCANCODE_KP_MINUS;
}

static void CycleSpeedMultiplier(void)
{
    if (++sSpeedMultiplier > HOST_SPEED_MAX_MULTIPLIER)
        sSpeedMultiplier = 1;
}

static void DecreaseSpeedMultiplier(void)
{
    if (sSpeedMultiplier > 1)
        sSpeedMultiplier--;
}

static void UpdateDebugWindowTitle(void)
{
    char title[192];

    if (sWindow == NULL)
        return;
    if (sMapWarpInputActive)
#ifdef _WIN32
        snprintf(title, sizeof(title), "%s | F2 Warp: enter mapgroup mapnum in console", sBaseWindowTitle);
#else
        snprintf(title, sizeof(title), "%s | F2 Warp: %s_", sBaseWindowTitle, sMapWarpInput);
#endif
    else if (sNoClipEnabled)
        snprintf(title, sizeof(title), "%s | F1 No-clip: ON", sBaseWindowTitle);
    else
        snprintf(title, sizeof(title), "%s | F1 No-clip: OFF", sBaseWindowTitle);
    SDL_SetWindowTitle(sWindow, title);
}

static void ToggleNoClip(void)
{
    sNoClipEnabled = !sNoClipEnabled;
    UpdateDebugWindowTitle();
    fprintf(stderr, "[host] no-clip %s.\n", sNoClipEnabled ? "enabled" : "disabled");
    fflush(stderr);
}

#ifdef _WIN32
static int SDLCALL ReadMapWarpConsoleInput(void *unused)
{
    char input[sizeof(sMapWarpInput)];
    unsigned int mapGroup, mapNum;
    DWORD bytesRead;
    HANDLE inputHandle = GetStdHandle(STD_INPUT_HANDLE);
    size_t inputLength = 0;
    bool readSucceeded = inputHandle != NULL && inputHandle != INVALID_HANDLE_VALUE;
    bool lineComplete = false;
    bool valid;

    (void)unused;
    while (readSucceeded && !lineComplete && inputLength < sizeof(input) - 1)
    {
        char chunk[sizeof(input)];
        size_t i;

        bytesRead = 0;
        readSucceeded = ReadFile(inputHandle, chunk, sizeof(chunk), &bytesRead, NULL) != 0;
        if (!readSucceeded || bytesRead == 0)
            break;
        for (i = 0; i < bytesRead && inputLength < sizeof(input) - 1; i++)
        {
            if (chunk[i] == '\r' || chunk[i] == '\n')
            {
                lineComplete = true;
                break;
            }
            input[inputLength++] = chunk[i];
        }
    }
    input[inputLength] = '\0';
    valid = inputLength > 0
         && sscanf(input, "%u %u", &mapGroup, &mapNum) == 2
         && mapGroup <= UINT8_MAX && mapNum <= UINT8_MAX;

    LockInputState();
    if (sMapWarpInputActive)
    {
        if (valid)
        {
            sMapWarpRequestGroup = (u8)mapGroup;
            sMapWarpRequestNum = (u8)mapNum;
            sMapWarpRequestPending = true;
        }
        sMapWarpInputActive = false;
        sMapWarpConsoleInputComplete = true;
    }
    UnlockInputState();

    if (valid)
        fprintf(stderr, "[host] F2 warp queued: %u %u.\n", mapGroup, mapNum);
    else
        fprintf(stderr, "[host] F2 warp: invalid input.\n");
    fflush(stderr);
    return 0;
}
#endif

static void BeginMapWarpInput(void)
{
#ifdef _WIN32
    SDL_Thread *thread;
#endif

    sMapWarpInputActive = true;
    sMapWarpInputLength = 0;
    sMapWarpInput[0] = '\0';
#ifdef _WIN32
    thread = SDL_CreateThread(ReadMapWarpConsoleInput, "map-warp-console", NULL);
    if (thread == NULL)
    {
        sMapWarpInputActive = false;
        fprintf(stderr, "[host] F2 warp input thread failed: %s\n", SDL_GetError());
    }
    else
    {
        SDL_DetachThread(thread);
    }
#else
    SDL_StartTextInput();
#endif
    UpdateDebugWindowTitle();
    fprintf(stderr, "[host] F2 warp: enter mapgroup mapnum in this console, then press Enter: ");
    fflush(stderr);
}

#ifndef _WIN32
static void FinishMapWarpInput(void)
{
    unsigned int mapGroup, mapNum;

    sMapWarpInputActive = false;
    SDL_StopTextInput();
    if (sscanf(sMapWarpInput, "%u %u", &mapGroup, &mapNum) == 2
     && mapGroup <= UINT8_MAX && mapNum <= UINT8_MAX)
    {
        sMapWarpRequestGroup = (u8)mapGroup;
        sMapWarpRequestNum = (u8)mapNum;
        sMapWarpRequestPending = true;
        fprintf(stderr, " queued.\n");
    }
    else
    {
        fprintf(stderr, " invalid input.\n");
    }
    UpdateDebugWindowTitle();
    fflush(stderr);
}
#endif

static void HandleDebugKeyDown(const SDL_KeyboardEvent *event)
{
    if (event->repeat != 0)
        return;
    if (event->keysym.sym == SDLK_F1 || event->keysym.scancode == SDL_SCANCODE_F1)
    {
#ifndef _WIN32
        ToggleNoClip();
#endif
    }
    else if ((event->keysym.sym == SDLK_F2 || event->keysym.scancode == SDL_SCANCODE_F2)
          && !sMapWarpInputActive)
    {
#ifndef _WIN32
        BeginMapWarpInput();
#endif
    }
#ifndef _WIN32
    else if (sMapWarpInputActive
          && (event->keysym.sym == SDLK_RETURN || event->keysym.sym == SDLK_KP_ENTER))
    {
        FinishMapWarpInput();
    }
    else if (sMapWarpInputActive && event->keysym.sym == SDLK_ESCAPE)
    {
        sMapWarpInputActive = false;
        SDL_StopTextInput();
        UpdateDebugWindowTitle();
        fprintf(stderr, " canceled.\n");
        fflush(stderr);
    }
    else if (sMapWarpInputActive && event->keysym.sym == SDLK_BACKSPACE
          && sMapWarpInputLength > 0)
    {
        sMapWarpInput[--sMapWarpInputLength] = '\0';
        UpdateDebugWindowTitle();
    }
#endif
}

static bool KeyboardFastForwardState(void)
{
    const Uint8 *state = SDL_GetKeyboardState(NULL);
    bool held = state != NULL && state[SDL_SCANCODE_SPACE] != 0;

#ifdef _WIN32
    held = held || (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
#endif

    return held;
}

#ifdef _WIN32
static bool WindowsSpeedCycleState(void)
{
    return (GetAsyncKeyState(VK_OEM_PLUS) & 0x8000) != 0
        || (GetAsyncKeyState(VK_ADD) & 0x8000) != 0;
}

static bool WindowsSpeedDecreaseState(void)
{
    return (GetAsyncKeyState(VK_OEM_MINUS) & 0x8000) != 0
        || (GetAsyncKeyState(VK_SUBTRACT) & 0x8000) != 0;
}
#endif

static u16 KeyboardStateToButtons(void)
{
    const Uint8 *state = SDL_GetKeyboardState(NULL);
    u16 keys = 0;

    if (state[SDL_SCANCODE_Z])         keys |= A_BUTTON;
    if (state[SDL_SCANCODE_X])         keys |= B_BUTTON;
    if (state[SDL_SCANCODE_RETURN]
     || state[SDL_SCANCODE_KP_ENTER])  keys |= START_BUTTON;
    if (state[SDL_SCANCODE_BACKSLASH]) keys |= SELECT_BUTTON;
    if (state[SDL_SCANCODE_A])         keys |= L_BUTTON;
    if (state[SDL_SCANCODE_S])         keys |= R_BUTTON;
    if (state[SDL_SCANCODE_UP])        keys |= DPAD_UP;
    if (state[SDL_SCANCODE_DOWN])      keys |= DPAD_DOWN;
    if (state[SDL_SCANCODE_LEFT])      keys |= DPAD_LEFT;
    if (state[SDL_SCANCODE_RIGHT])     keys |= DPAD_RIGHT;

#ifdef _WIN32
    // Some Windows keyboard layouts do not provide a useful SDL scancode.
    // Poll the virtual-key state as a final fallback for the game controls.
    if (GetAsyncKeyState('Z') & 0x8000)      keys |= A_BUTTON;
    if (GetAsyncKeyState('X') & 0x8000)      keys |= B_BUTTON;
    if (GetAsyncKeyState('A') & 0x8000)      keys |= L_BUTTON;
    if (GetAsyncKeyState('S') & 0x8000)      keys |= R_BUTTON;
    if (GetAsyncKeyState(VK_RETURN) & 0x8000) keys |= START_BUTTON;
    if (GetAsyncKeyState(VK_BACK) & 0x8000)   keys |= B_BUTTON;
    if (GetAsyncKeyState(VK_UP) & 0x8000)     keys |= DPAD_UP;
    if (GetAsyncKeyState(VK_DOWN) & 0x8000)   keys |= DPAD_DOWN;
    if (GetAsyncKeyState(VK_LEFT) & 0x8000)   keys |= DPAD_LEFT;
    if (GetAsyncKeyState(VK_RIGHT) & 0x8000)  keys |= DPAD_RIGHT;
#endif

    return keys;
}

static u16 ControllerButtonToGba(Uint8 button)
{
    switch (button)
    {
    case SDL_CONTROLLER_BUTTON_A:
        return A_BUTTON;
    case SDL_CONTROLLER_BUTTON_B:
        return B_BUTTON;
    case SDL_CONTROLLER_BUTTON_BACK:
        return SELECT_BUTTON;
    case SDL_CONTROLLER_BUTTON_START:
        return START_BUTTON;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
        return L_BUTTON;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
        return R_BUTTON;
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        return DPAD_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        return DPAD_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        return DPAD_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        return DPAD_RIGHT;
    default:
        return 0;
    }
}

static void OpenController(int deviceIndex)
{
    if (sController == NULL && SDL_IsGameController(deviceIndex))
        sController = SDL_GameControllerOpen(deviceIndex);
}

static void OpenFirstController(void)
{
    for (int i = 0; i < SDL_NumJoysticks() && sController == NULL; i++)
        OpenController(i);
}

static bool ControllerEventMatches(SDL_JoystickID instanceId)
{
    if (sController == NULL)
        return true;
    return SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(sController)) == instanceId;
}

static void SetControllerAxis(Uint8 axis, Sint16 value)
{
    u16 negative;
    u16 positive;

    if (axis == SDL_CONTROLLER_AXIS_LEFTX)
    {
        negative = DPAD_LEFT;
        positive = DPAD_RIGHT;
    }
    else if (axis == SDL_CONTROLLER_AXIS_LEFTY)
    {
        negative = DPAD_UP;
        positive = DPAD_DOWN;
    }
    else
    {
        return;
    }

    sControllerAxisKeys &= ~(negative | positive);
    if (value < -CONTROLLER_DEAD_ZONE)
        sControllerAxisKeys |= negative;
    else if (value > CONTROLLER_DEAD_ZONE)
        sControllerAxisKeys |= positive;
}

static uint32_t GbaColorToArgb(u16 color)
{
    uint32_t red = (color & 0x1F) * 255 / 31;
    uint32_t green = ((color >> 5) & 0x1F) * 255 / 31;
    uint32_t blue = ((color >> 10) & 0x1F) * 255 / 31;

    return 0xFF000000 | (red << 16) | (green << 8) | blue;
}

static uint32_t GbaOverlayColorToArgb(u16 color)
{
    return (color & 0x8000) != 0 ? GbaColorToArgb(color) : 0;
}

static SDL_Surface *LoadSpeedOverlayBmp(void)
{
    static const char *const relativePaths[] =
    {
        SPEED_OVERLAY_PATH,
        "../../" SPEED_OVERLAY_PATH,
    };
    SDL_Surface *surface;
    char *basePath;

    for (size_t i = 0; i < sizeof(relativePaths) / sizeof(relativePaths[0]); i++)
    {
        surface = SDL_LoadBMP(relativePaths[i]);
        if (surface != NULL)
            return surface;
    }

    basePath = SDL_GetBasePath();
    if (basePath != NULL)
    {
        for (size_t i = 0; i < sizeof(relativePaths) / sizeof(relativePaths[0]); i++)
        {
            size_t pathSize = SDL_strlen(basePath)
                            + SDL_strlen(relativePaths[i]) + 1;
            char *path = SDL_malloc(pathSize);

            if (path != NULL)
            {
                SDL_snprintf(path, pathSize, "%s%s", basePath, relativePaths[i]);
                surface = SDL_LoadBMP(path);
                SDL_free(path);
                if (surface != NULL)
                {
                    SDL_free(basePath);
                    return surface;
                }
            }
        }
        SDL_free(basePath);
    }

    fprintf(stderr, "Speed overlay image was not found: %s\n", SPEED_OVERLAY_PATH);
    return NULL;
}

static bool DrawSpeedOverlay(void)
{
    SDL_Rect source;
    SDL_Rect destination = {
        DISPLAY_WIDTH - SPEED_OVERLAY_CELL_WIDTH - 3,
        2,
        SPEED_OVERLAY_CELL_WIDTH,
        SPEED_OVERLAY_CELL_HEIGHT,
    };
    u32 cell;

    if (!sFastForwardHeld && sSpeedMultiplier == 1)
        return true;

    cell = sFastForwardHeld ? SPEED_OVERLAY_CELL_COUNT - 1
                            : sSpeedMultiplier - 2;
    source.x = cell * SPEED_OVERLAY_CELL_WIDTH;
    source.y = 0;
    source.w = SPEED_OVERLAY_CELL_WIDTH;
    source.h = SPEED_OVERLAY_CELL_HEIGHT;
    return SDL_RenderCopy(sRenderer, sSpeedOverlayTexture,
                          &source, &destination) == 0;
}

static bool CreateRenderer(void)
{
    SDL_Surface *speedOverlay;

    // native_main.c owns the 59.7275 Hz GBA frame clock.  Do not let SDL add
    // a second (usually 60 Hz) present clock here: the two clocks drift and
    // make queued audio periodically lead or lag the rendered frame.
    sRenderer = SDL_CreateRenderer(sWindow, -1, SDL_RENDERER_ACCELERATED);
    if (sRenderer == NULL)
        sRenderer = SDL_CreateRenderer(sWindow, -1, SDL_RENDERER_SOFTWARE);
    if (sRenderer == NULL)
        return false;

    if (SDL_RenderSetLogicalSize(sRenderer, DISPLAY_WIDTH, DISPLAY_HEIGHT) != 0)
        return false;
    if (SDL_RenderSetIntegerScale(sRenderer, SDL_TRUE) != 0)
        return false;

    sTexture = SDL_CreateTexture(sRenderer, SDL_PIXELFORMAT_ARGB8888,
                                 SDL_TEXTUREACCESS_STREAMING,
                                 DISPLAY_WIDTH, DISPLAY_HEIGHT);
    sOverlayTexture = SDL_CreateTexture(sRenderer, SDL_PIXELFORMAT_ARGB8888,
                                        SDL_TEXTUREACCESS_STREAMING,
                                        DISPLAY_WIDTH, DISPLAY_HEIGHT);
    if (sTexture == NULL || sOverlayTexture == NULL)
        return false;

    SDL_SetTextureBlendMode(sTexture, SDL_BLENDMODE_NONE);
    SDL_SetTextureBlendMode(sOverlayTexture, SDL_BLENDMODE_BLEND);

    speedOverlay = LoadSpeedOverlayBmp();
    if (speedOverlay == NULL)
        return false;
    if (speedOverlay->w != SPEED_OVERLAY_CELL_WIDTH * SPEED_OVERLAY_CELL_COUNT
     || speedOverlay->h != SPEED_OVERLAY_CELL_HEIGHT)
    {
        fprintf(stderr, "Speed overlay image has invalid dimensions: %dx%d\n",
                speedOverlay->w, speedOverlay->h);
        SDL_FreeSurface(speedOverlay);
        return false;
    }
    SDL_SetColorKey(speedOverlay, SDL_TRUE,
                    SDL_MapRGB(speedOverlay->format, 255, 0, 255));
    sSpeedOverlayTexture = SDL_CreateTextureFromSurface(sRenderer, speedOverlay);
    SDL_FreeSurface(speedOverlay);
    if (sSpeedOverlayTexture == NULL)
        return false;
    SDL_SetTextureBlendMode(sSpeedOverlayTexture, SDL_BLENDMODE_BLEND);
    return true;
}

static void CloseAudio(void)
{
    if (sAudioDevice != 0)
    {
        SDL_ClearQueuedAudio(sAudioDevice);
        SDL_CloseAudioDevice(sAudioDevice);
    }
    sAudioDevice = 0;
    sAudioRate = 0;
    sAudioUnavailable = false;
}

static bool EnsureAudio(u32 sampleRate)
{
    SDL_AudioSpec want;
    SDL_AudioSpec have;

    if (sampleRate == 0)
        return false;
    if (sAudioDevice != 0)
    {
        if (sAudioRate == (int)sampleRate)
            return true;
        CloseAudio();
    }
    if (sAudioUnavailable)
        return false;

    if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0
     && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
    {
        fprintf(stderr, "SDL audio initialization failed: %s\n", SDL_GetError());
        sAudioUnavailable = true;
        return false;
    }

    SDL_zero(want);
    want.freq = (int)sampleRate;
    want.format = AUDIO_S8;
    want.channels = 2;
    want.samples = 512;
    sAudioDevice = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (sAudioDevice == 0)
    {
        fprintf(stderr, "SDL audio device unavailable: %s\n", SDL_GetError());
        sAudioUnavailable = true;
        return false;
    }
    if (have.format != AUDIO_S8 || have.channels != 2 || have.freq != (int)sampleRate)
    {
        fprintf(stderr, "SDL audio format mismatch (got %d Hz, 0x%04X, %u channels)\n",
                have.freq, have.format, have.channels);
        SDL_CloseAudioDevice(sAudioDevice);
        sAudioDevice = 0;
        sAudioUnavailable = true;
        return false;
    }

    sAudioRate = have.freq;
    SDL_PauseAudioDevice(sAudioDevice, 0);
    return true;
}

bool Platform_Init(const char *title, int scale, bool hidden)
{
    Uint32 windowFlags = hidden ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN;

    if (sInitialized)
        return true;
    if (scale < 1)
        scale = 1;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER
               | SDL_INIT_GAMECONTROLLER) != 0)
    {
        fprintf(stderr, "SDL initialization failed: %s\n", SDL_GetError());
        return false;
    }

    sInputMutex = SDL_CreateMutex();
    if (sInputMutex == NULL)
    {
        fprintf(stderr, "SDL input mutex creation failed: %s\n", SDL_GetError());
        Platform_Shutdown();
        return false;
    }

    // Keep the GBA's discrete pixels crisp when SDL scales the logical frame.
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

    sWindow = SDL_CreateWindow(title,
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               DISPLAY_WIDTH * scale, DISPLAY_HEIGHT * scale,
                               windowFlags | SDL_WINDOW_RESIZABLE);
    if (sWindow == NULL || !CreateRenderer())
    {
        fprintf(stderr, "SDL video initialization failed: %s\n", SDL_GetError());
        Platform_Shutdown();
        return false;
    }

    snprintf(sBaseWindowTitle, sizeof(sBaseWindowTitle), "%s", title != NULL ? title : "pokeemerald");

    sVBlankSemaphore = SDL_CreateSemaphore(0);
    if (sVBlankSemaphore == NULL)
    {
        fprintf(stderr, "SDL semaphore creation failed: %s\n", SDL_GetError());
        Platform_Shutdown();
        return false;
    }

    SDL_AtomicSet(&sFramePending, 0);
    sKeyboardKeys = 0;
    sControllerKeys = 0;
    sControllerAxisKeys = 0;
    sKeyboardFocused = true;
    sSpeedMultiplier = 1;
    sFastForwardHeld = false;
    sNoClipEnabled = false;
    sMapWarpInputActive = false;
    sMapWarpRequestPending = false;
    sMapWarpInputLength = 0;
    sMapWarpInput[0] = '\0';
    UpdateDebugWindowTitle();
#ifdef _WIN32
    sMapWarpConsoleInputComplete = false;
    sWindowsSpeedCycleHeld = false;
    sWindowsSpeedDecreaseHeld = false;
    sWindowsDebugF1Held = false;
    sWindowsDebugF2Held = false;
#endif
    OpenFirstController();
    SDL_AtomicSet(&sQuitRequested, 0);
    // Start outside the visible scanlines so the first GPU-register writes are
    // committed immediately, matching the GBA's post-VBlank state.
    REG_VCOUNT = DISPLAY_HEIGHT + 1;
    REG_DISPSTAT = 0;
    sInitialized = true;
    return true;
}

void Platform_RequestQuit(void)
{
    SDL_AtomicSet(&sQuitRequested, 1);
    if (sVBlankSemaphore != NULL && SDL_AtomicCAS(&sFramePending, 1, 0))
        SDL_SemPost(sVBlankSemaphore);
}

void Platform_OnMapLoaded(u16 mapGroup, u16 mapNum)
{
    Map3DCollision_OnMapLoaded(mapGroup, mapNum);
    Map3DRenderer_OnMapLoaded(mapGroup, mapNum);
}

void Platform_Shutdown(void)
{
    Platform_RequestQuit();

    LockInputState();

    CloseAudio();

    if (sController != NULL)
        SDL_GameControllerClose(sController);

    if (sVBlankSemaphore != NULL)
        SDL_DestroySemaphore(sVBlankSemaphore);
    Map3DRenderer_Shutdown();
    if (sSpeedOverlayTexture != NULL)
        SDL_DestroyTexture(sSpeedOverlayTexture);
    if (sOverlayTexture != NULL)
        SDL_DestroyTexture(sOverlayTexture);
    if (sTexture != NULL)
        SDL_DestroyTexture(sTexture);
    if (sRenderer != NULL)
        SDL_DestroyRenderer(sRenderer);
    if (sWindow != NULL)
        SDL_DestroyWindow(sWindow);

    sVBlankSemaphore = NULL;
    sController = NULL;
    sSpeedOverlayTexture = NULL;
    sOverlayTexture = NULL;
    sTexture = NULL;
    sRenderer = NULL;
    sWindow = NULL;
    sKeyboardKeys = 0;
    sControllerKeys = 0;
    sControllerAxisKeys = 0;
    sKeyboardFocused = false;
    sSpeedMultiplier = 1;
    sFastForwardHeld = false;
#ifdef _WIN32
    sWindowsSpeedCycleHeld = false;
    sWindowsSpeedDecreaseHeld = false;
#endif
    UnlockInputState();
    if (sInputMutex != NULL)
        SDL_DestroyMutex(sInputMutex);
    sInputMutex = NULL;
    SDL_AtomicSet(&sQuitRequested, 0);
    sInitialized = false;
    SDL_Quit();
}

void Platform_QueueAudio(const s8 *right, const s8 *left, u32 sampleCount,
                         u32 sampleRate)
{
    Sint8 *interleaved;
    size_t byteCount;
    const Uint32 maxQueuedBytes = (Uint32)PCM_DMA_BUF_SIZE * 2 * 4;

    if (!sInitialized || right == NULL || left == NULL || sampleCount == 0
     || sampleCount > PCM_DMA_BUF_SIZE || !EnsureAudio(sampleRate))
        return;

    byteCount = (size_t)sampleCount * 2;
    // A stalled/slow audio device must not let the game allocate an
    // unbounded SDL queue.  The next VBlank will retry once the backlog has
    // drained below four target blocks.
    if (SDL_GetQueuedAudioSize(sAudioDevice) > maxQueuedBytes)
        return;
    interleaved = SDL_malloc(byteCount);
    if (interleaved == NULL)
        return;

    // SDL's stereo order is left/right, while the target buffer is FIFO A
    // (right) followed by FIFO B (left).
    for (u32 i = 0; i < sampleCount; i++)
    {
        interleaved[i * 2] = left[i];
        interleaved[i * 2 + 1] = right[i];
    }

    if (SDL_QueueAudio(sAudioDevice, interleaved, (Uint32)byteCount) < 0)
        fprintf(stderr, "SDL audio queue failed: %s\n", SDL_GetError());
    SDL_free(interleaved);
}

u64 Platform_GetGbaCycleCount(void)
{
    u64 counter = SDL_GetPerformanceCounter();
    u64 frequency = SDL_GetPerformanceFrequency();

    if (frequency == 0)
        return 0;
    return (counter / frequency) * 16777216u
         + ((counter % frequency) * 16777216u) / frequency;
}

void Platform_CycleCountStart(void)
{
    sCycleCountStart = Platform_GetGbaCycleCount();
}

u32 Platform_CycleCountEnd(void)
{
    return (u32)(Platform_GetGbaCycleCount() - sCycleCountStart);
}

bool Platform_PumpEvents(void)
{
    SDL_Event event;
    bool result = true;
#ifdef _WIN32
    bool speedCycleHandled = false;
    bool speedDecreaseHandled = false;
#endif

    LockInputState();

    while (SDL_PollEvent(&event))
    {
        if (event.type == SDL_QUIT)
        {
            Platform_RequestQuit();
            result = false;
            break;
        }
        if (event.type == SDL_WINDOWEVENT)
        {
            if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
            {
                sKeyboardKeys = 0;
                sFastForwardHeld = false;
#ifdef _WIN32
                sWindowsSpeedCycleHeld = false;
                sWindowsSpeedDecreaseHeld = false;
                sWindowsDebugF1Held = false;
                sWindowsDebugF2Held = false;
#endif
                sKeyboardFocused = false;
            }
            else if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
            {
                sKeyboardFocused = true;
            }
        }
        if (event.type == SDL_MOUSEWHEEL)
        {
            int wheelSteps = event.wheel.y;
            if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
                wheelSteps = -wheelSteps;
            Map3DRenderer_AdjustPitch(wheelSteps);
        }
        if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP)
        {
            if (event.type == SDL_KEYDOWN)
            {
                HandleDebugKeyDown(&event.key);
            }
            u16 button = ScancodeToButton(event.key.keysym.scancode);
            if (button == 0)
                button = KeycodeToButton(event.key.keysym.sym);
            if (event.type == SDL_KEYDOWN)
                sKeyboardKeys |= button;
            else
                sKeyboardKeys &= ~button;

            if (event.key.keysym.sym == SDLK_SPACE
             || event.key.keysym.scancode == SDL_SCANCODE_SPACE)
                sFastForwardHeld = event.type == SDL_KEYDOWN;

            if (event.type == SDL_KEYDOWN
             && event.key.repeat == 0
             && IsSpeedCycleKey(&event.key))
            {
                CycleSpeedMultiplier();
#ifdef _WIN32
                speedCycleHandled = true;
#endif
            }
            if (event.type == SDL_KEYDOWN
             && event.key.repeat == 0
             && IsSpeedDecreaseKey(&event.key))
            {
                DecreaseSpeedMultiplier();
#ifdef _WIN32
                speedDecreaseHandled = true;
#endif
            }
        }
        if (event.type == SDL_TEXTINPUT && sMapWarpInputActive)
        {
            size_t inputLength = strlen(event.text.text);
            if (sMapWarpInputLength + inputLength < sizeof(sMapWarpInput))
            {
                memcpy(sMapWarpInput + sMapWarpInputLength, event.text.text, inputLength);
                sMapWarpInputLength += inputLength;
                sMapWarpInput[sMapWarpInputLength] = '\0';
                UpdateDebugWindowTitle();
                fprintf(stderr, "%s", event.text.text);
                fflush(stderr);
            }
        }
        if (event.type == SDL_CONTROLLERDEVICEADDED)
        {
            OpenController(event.cdevice.which);
        }
        else if (event.type == SDL_CONTROLLERDEVICEREMOVED
              && sController != NULL && ControllerEventMatches(event.cdevice.which))
        {
            SDL_GameControllerClose(sController);
            sController = NULL;
            sControllerKeys = 0;
            sControllerAxisKeys = 0;
            OpenFirstController();
        }
        else if ((event.type == SDL_CONTROLLERBUTTONDOWN
               || event.type == SDL_CONTROLLERBUTTONUP)
              && ControllerEventMatches(event.cbutton.which))
        {
            u16 button = ControllerButtonToGba(event.cbutton.button);
            if (event.type == SDL_CONTROLLERBUTTONDOWN)
                sControllerKeys |= button;
            else
                sControllerKeys &= ~button;
        }
        else if (event.type == SDL_CONTROLLERAXISMOTION
              && ControllerEventMatches(event.caxis.which))
        {
            SetControllerAxis(event.caxis.axis, event.caxis.value);
        }
    }

    // The event queue can lose a transition while a Windows window is being
    // focused or moved. In a focused real window, the physical state is the
    // authoritative state (which also prevents a missed KEYUP from sticking
    // a button). Hidden/headless smoke windows keep their synthetic events.
    if (sKeyboardFocused)
    {
        u16 stateKeys = KeyboardStateToButtons();
        if (sWindow != NULL
         && (SDL_GetWindowFlags(sWindow) & SDL_WINDOW_INPUT_FOCUS) != 0)
            sKeyboardKeys = stateKeys;
        else
            sKeyboardKeys |= stateKeys;

        if (sWindow != NULL
         && (SDL_GetWindowFlags(sWindow) & SDL_WINDOW_INPUT_FOCUS) != 0)
            sFastForwardHeld = KeyboardFastForwardState();
    }
#ifdef _WIN32
    {
        bool speedCycleHeld = sKeyboardFocused && WindowsSpeedCycleState();
        bool speedDecreaseHeld = sKeyboardFocused && WindowsSpeedDecreaseState();
        bool debugF1Held = sKeyboardFocused && (GetAsyncKeyState(VK_F1) & 0x8000) != 0;
        bool debugF2Held = sKeyboardFocused && (GetAsyncKeyState(VK_F2) & 0x8000) != 0;

        if (sMapWarpConsoleInputComplete)
        {
            sMapWarpConsoleInputComplete = false;
            UpdateDebugWindowTitle();
        }

        if (speedCycleHeld && !sWindowsSpeedCycleHeld && !speedCycleHandled)
            CycleSpeedMultiplier();
        if (speedDecreaseHeld
         && !sWindowsSpeedDecreaseHeld
         && !speedDecreaseHandled)
            DecreaseSpeedMultiplier();
        if (debugF1Held && !sWindowsDebugF1Held)
            ToggleNoClip();
        if (debugF2Held && !sWindowsDebugF2Held && !sMapWarpInputActive)
            BeginMapWarpInput();
        sWindowsSpeedCycleHeld = speedCycleHeld;
        sWindowsSpeedDecreaseHeld = speedDecreaseHeld;
        sWindowsDebugF1Held = debugF1Held;
        sWindowsDebugF2Held = debugF2Held;
    }
#endif
    UnlockInputState();
    return result;
}

bool Platform_IsQuitRequested(void)
{
    return SDL_AtomicGet(&sQuitRequested) != 0;
}

bool Platform_PresentFrame(void)
{
    static u16 gbaPixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];
    static u16 gbaOverlayPixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];
    static u8 gbaObjectMask[DISPLAY_WIDTH * DISPLAY_HEIGHT];
    static uint32_t argbPixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];
    static uint32_t argbOverlayPixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];
    SDL_Rect viewport = {0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT};
    bool map3DActive;

    if (!sInitialized)
        return false;

    map3DActive = (gMain.callback2 == CB2_Overworld
                || gMain.callback2 == CB2_OverworldBasic)
               && Map3DRenderer_SyncMap();
    if (map3DActive)
        DrawFrameLayersWithObjectMask(gbaPixels, gbaOverlayPixels, gbaObjectMask);
    else
        DrawFrame(gbaPixels);
    for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
    {
        argbPixels[i] = GbaColorToArgb(gbaPixels[i]);
        if (map3DActive)
            argbOverlayPixels[i] = GbaOverlayColorToArgb(gbaOverlayPixels[i]);
    }
    if (SDL_UpdateTexture(sTexture, NULL, argbPixels,
                          DISPLAY_WIDTH * sizeof(argbPixels[0])) != 0)
        return false;
    if (SDL_RenderClear(sRenderer) != 0)
        return false;
    if (SDL_RenderCopy(sRenderer, sTexture, NULL, NULL) != 0)
        return false;
    if (map3DActive)
    {
        if (SDL_UpdateTexture(sOverlayTexture, NULL, argbOverlayPixels,
                              DISPLAY_WIDTH * sizeof(argbOverlayPixels[0])) != 0)
            return false;
        Map3DRenderer_Render(sRenderer, &viewport);
        if (SDL_RenderCopy(sRenderer, sOverlayTexture, NULL, NULL) != 0)
            return false;
        Map3DRenderer_RenderObjectOcclusion(sRenderer, &viewport, gbaObjectMask);
    }
    if (!DrawSpeedOverlay())
        return false;

    SDL_RenderPresent(sRenderer);

    REG_VCOUNT = DISPLAY_HEIGHT;
    REG_DISPSTAT |= DISPSTAT_VBLANK;
    RunDMAs(DMA_VBLANK);
    if (REG_IME != 0
     && (REG_IE & INTR_FLAG_VBLANK)
     && (REG_DISPSTAT & DISPSTAT_VBLANK_INTR))
        gIntrTable[4]();
    REG_DISPSTAT &= ~DISPSTAT_VBLANK;
    REG_VCOUNT = DISPLAY_HEIGHT + 1;
    return true;
}

bool Platform_PresentPendingFrame(void)
{
    bool result;

    if (!SDL_AtomicCAS(&sFramePending, 1, 0))
        return false;

    result = Platform_PresentFrame();
    SDL_SemPost(sVBlankSemaphore);
    return result;
}

bool Platform_IsFramePending(void)
{
    return SDL_AtomicGet(&sFramePending) != 0;
}

bool Platform_ReadPixel(int x, int y, uint32_t *pixel)
{
    SDL_Rect rect = {x, y, 1, 1};

    if (!sInitialized || pixel == NULL)
        return false;
    return SDL_RenderReadPixels(sRenderer, &rect, SDL_PIXELFORMAT_ARGB8888,
                                pixel, sizeof(*pixel)) == 0;
}

u16 Platform_GetKeyInput(void)
{
    u16 keys;

    LockInputState();
    keys = sKeyboardKeys | sControllerKeys | sControllerAxisKeys;
    UnlockInputState();
    return keys;
}

bool Platform_IsNoClipEnabled(void)
{
    bool enabled;

    LockInputState();
    enabled = sNoClipEnabled;
    UnlockInputState();
    return enabled;
}

bool Platform_TakeMapWarpRequest(u8 *mapGroup, u8 *mapNum)
{
    bool pending;

    if (mapGroup == NULL || mapNum == NULL)
        return false;
    LockInputState();
    pending = sMapWarpRequestPending;
    if (pending)
    {
        *mapGroup = sMapWarpRequestGroup;
        *mapNum = sMapWarpRequestNum;
        sMapWarpRequestPending = false;
    }
    UnlockInputState();
    return pending;
}

u32 Platform_GetSpeedMultiplier(void)
{
    u32 multiplier;

    LockInputState();
    multiplier = sSpeedMultiplier;
    UnlockInputState();
    return multiplier;
}

bool Platform_IsFastForward(void)
{
    bool fastForward;

    LockInputState();
    fastForward = sFastForwardHeld;
    UnlockInputState();
    return fastForward;
}

void VBlankIntrWait(void)
{
    if (!sInitialized)
        return;

    SDL_AtomicSet(&sFramePending, 1);
    if (Platform_IsQuitRequested())
        return;
    SDL_SemWait(sVBlankSemaphore);
}

void SoftReset(u32 resetFlags)
{
    (void)resetFlags;
    Platform_RequestQuit();
    Platform_ExitGameThread();
}

#endif // PLATFORM_SDL2
