#ifdef PLATFORM_SDL2

#include <setjmp.h>

#include <SDL2/SDL.h>

#include "platform.h"

void AgbMain(void);

static jmp_buf sGameThreadExit;

static void PaceHostFrame(Uint64 *nextFrame, Uint64 framePeriod)
{
    Uint64 now;

    if (framePeriod == 0)
    {
        // Space-held fast-forward is intentionally uncapped. The game thread
        // still gates each frame through the VBlank semaphore, so this does
        // not create duplicate presentations.
        *nextFrame = SDL_GetPerformanceCounter();
        return;
    }

    now = SDL_GetPerformanceCounter();
    if (now < *nextFrame)
    {
        Uint64 remaining = *nextFrame - now;
        Uint32 milliseconds = (Uint32)((remaining * 1000) /
                                       SDL_GetPerformanceFrequency());

        if (milliseconds != 0)
            SDL_Delay(milliseconds);

        // SDL_Delay is intentionally coarse on Windows. Spin only for the
        // small remainder so each VBlank stays on the 59.7275 Hz cadence.
        while ((now = SDL_GetPerformanceCounter()) < *nextFrame)
            SDL_Delay(0);
    }
    else if (now - *nextFrame > framePeriod * 15)
    {
        // A long synchronous load should not make every subsequent frame
        // run back-to-back while the deadline catches up.
        *nextFrame = now;
    }

    *nextFrame += framePeriod;
}

static Uint64 GetHostFramePeriod(Uint64 baseFramePeriod)
{
    Uint64 period;
    u32 multiplier;

    if (Platform_IsFastForward())
        return 0;

    multiplier = Platform_GetSpeedMultiplier();
    if (multiplier == 0)
        multiplier = 1;

    period = baseFramePeriod / multiplier;
    return period == 0 ? 1 : period;
}

void Platform_ExitGameThread(void)
{
    longjmp(sGameThreadExit, 1);
}

static int GameThread(void *unused)
{
    (void)unused;
    if (setjmp(sGameThreadExit) == 0)
        AgbMain();
    return 0;
}

int main(int argc, char **argv)
{
    SDL_Thread *gameThread;
    int gameResult;
    Uint64 baseFramePeriod;
    Uint64 nextFrame;
    Uint64 framePeriod;

    (void)argc;
    (void)argv;

    if (!Platform_Init("Pokemon Emerald", 3, false))
        return 1;
    if (!Platform_InitSave("pokeemerald.sav"))
    {
        Platform_Shutdown();
        return 1;
    }

    gameThread = SDL_CreateThread(GameThread, "pokeemerald-game", NULL);
    if (gameThread == NULL)
    {
        Platform_FlushSave();
        Platform_Shutdown();
        return 1;
    }

    // The GBA LCD refreshes at 59.7275 Hz (280896 CPU cycles per frame),
    // rather than the nominal 60 Hz. Keep the host frame clock aligned with
    // the audio driver's pcmFreq and VBlank cadence.
    baseFramePeriod = (SDL_GetPerformanceFrequency() * 10000 + 597275 / 2) / 597275;
    framePeriod = baseFramePeriod;
    nextFrame = SDL_GetPerformanceCounter();

    while (!Platform_IsQuitRequested())
    {
        if (!Platform_PumpEvents())
            break;

        {
            Uint64 requestedPeriod = GetHostFramePeriod(baseFramePeriod);

            if (requestedPeriod != framePeriod)
            {
                // Do not carry a 1x deadline into a newly selected speed (or
                // vice versa); resume from the next frame at the new cadence.
                framePeriod = requestedPeriod;
                nextFrame = SDL_GetPerformanceCounter();
            }
        }

        if (Platform_IsFramePending())
        {
            PaceHostFrame(&nextFrame, framePeriod);
            Platform_PresentPendingFrame();
        }
        SDL_Delay(Platform_IsFastForward() ? 0 : 1);
    }

    SDL_WaitThread(gameThread, &gameResult);
    Platform_FlushSave();
    Platform_Shutdown();
    return gameResult;
}

#endif // PLATFORM_SDL2
