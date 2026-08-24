#ifdef PLATFORM_SDL2

#include <stdbool.h>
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
#include "constants/characters.h"
#include "fonts.h"
#include "platform.h"
#include "platform/dma.h"
#include "platform/framedraw.h"

extern void (*gIntrTable[])(void);

static SDL_Window *sWindow;
static SDL_Renderer *sRenderer;
static SDL_Texture *sTexture;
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

#define CONTROLLER_DEAD_ZONE 16000
#define HOST_SPEED_MAX_MULTIPLIER 9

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
        || event->keysym.sym == SDLK_KP_PLUS
        || event->keysym.scancode == SDL_SCANCODE_KP_PLUS
        || (event->keysym.sym == SDLK_EQUALS
         && (event->keysym.mod & KMOD_SHIFT) != 0);
}

static void CycleSpeedMultiplier(void)
{
    if (++sSpeedMultiplier > HOST_SPEED_MAX_MULTIPLIER)
        sSpeedMultiplier = 1;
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

// The speed indicator is a host overlay. It reuses the game's generated
// latin_small font asset, but is blitted after DrawFrame so it never consumes
// GBA windows, sprites, palettes, or VRAM.
static void DrawSpeedGlyph(uint32_t *pixels, u16 glyphId, int x, int y,
                           uint32_t color)
{
    const u8 *glyph = (const u8 *)(gFontSmallLatinGlyphs + 0x20 * glyphId);
    u32 width = gFontSmallLatinGlyphWidths[glyphId];

    if (width > 16)
        width = 16;

    for (u32 row = 0; row < 13; row++)
    {
        for (u32 column = 0; column < width; column++)
        {
            u32 tileOffset = (column >= 8 ? 0x10 : 0)
                           + (row >= 8 ? 0x20 : 0);
            const u8 *rowData = glyph + tileOffset + ((row & 7) * 2);
            u8 packed = rowData[(column & 7) / 4];
            u8 value = (packed >> ((column & 3) * 2)) & 3;
            int pixelX = x + (int)column;
            int pixelY = y + (int)row;

            if (value != 0
             && pixelX >= 0 && pixelX < DISPLAY_WIDTH
             && pixelY >= 0 && pixelY < DISPLAY_HEIGHT)
                pixels[pixelY * DISPLAY_WIDTH + pixelX] = color;
        }
    }
}

static u32 SpeedTextGlyphs(u16 *glyphs)
{
    u32 count = 0;

    if (sFastForwardHeld)
    {
        glyphs[count++] = CHAR_M;
        glyphs[count++] = CHAR_A;
        glyphs[count++] = CHAR_X;
    }
    else
    {
        u32 multiplier = sSpeedMultiplier;

        if (multiplier >= 10)
            glyphs[count++] = CHAR_0 + (multiplier / 10);
        glyphs[count++] = CHAR_0 + (multiplier % 10);
        glyphs[count++] = CHAR_x;
    }

    return count;
}

static void DrawSpeedOverlay(uint32_t *pixels)
{
    u16 glyphs[4];
    u32 count;
    u32 width = 0;
    int x;

    // Keep the normal 1x screen unobstructed. The indicator appears whenever
    // a user-selected multiplier or hold-to-accelerate mode is active.
    if (!sFastForwardHeld && sSpeedMultiplier == 1)
        return;

    count = SpeedTextGlyphs(glyphs);
    for (u32 i = 0; i < count; i++)
        width += gFontSmallLatinGlyphWidths[glyphs[i]] + (i + 1 < count);

    x = DISPLAY_WIDTH - (int)width - 3;
    // A one-pixel black shadow keeps the white asset legible over bright maps.
    for (u32 i = 0; i < count; i++)
    {
        DrawSpeedGlyph(pixels, glyphs[i], x + 1, 2 + 1, 0xFF000000);
        x += gFontSmallLatinGlyphWidths[glyphs[i]] + 1;
    }

    x = DISPLAY_WIDTH - (int)width - 3;
    for (u32 i = 0; i < count; i++)
    {
        DrawSpeedGlyph(pixels, glyphs[i], x, 2, 0xFFFFFFFF);
        x += gFontSmallLatinGlyphWidths[glyphs[i]] + 1;
    }
}

static bool CreateRenderer(void)
{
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
    return sTexture != NULL;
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

void Platform_Shutdown(void)
{
    Platform_RequestQuit();

    LockInputState();

    CloseAudio();

    if (sController != NULL)
        SDL_GameControllerClose(sController);

    if (sVBlankSemaphore != NULL)
        SDL_DestroySemaphore(sVBlankSemaphore);
    if (sTexture != NULL)
        SDL_DestroyTexture(sTexture);
    if (sRenderer != NULL)
        SDL_DestroyRenderer(sRenderer);
    if (sWindow != NULL)
        SDL_DestroyWindow(sWindow);

    sVBlankSemaphore = NULL;
    sController = NULL;
    sTexture = NULL;
    sRenderer = NULL;
    sWindow = NULL;
    sKeyboardKeys = 0;
    sControllerKeys = 0;
    sControllerAxisKeys = 0;
    sKeyboardFocused = false;
    sSpeedMultiplier = 1;
    sFastForwardHeld = false;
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
                sKeyboardFocused = false;
            }
            else if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
            {
                sKeyboardFocused = true;
            }
        }
        if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP)
        {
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
                CycleSpeedMultiplier();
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
    static uint32_t argbPixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];

    if (!sInitialized)
        return false;

    DrawFrame(gbaPixels);
    for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
        argbPixels[i] = GbaColorToArgb(gbaPixels[i]);
    DrawSpeedOverlay(argbPixels);

    if (SDL_UpdateTexture(sTexture, NULL, argbPixels,
                          DISPLAY_WIDTH * sizeof(argbPixels[0])) != 0)
        return false;
    if (SDL_RenderClear(sRenderer) != 0)
        return false;
    if (SDL_RenderCopy(sRenderer, sTexture, NULL, NULL) != 0)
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
