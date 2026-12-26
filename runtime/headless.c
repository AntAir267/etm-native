/* For test runs in a container, where only ETM_ variables come through (the release test's), set before anything
   starts SDL or reads the clock:
     ETM_VIDEO_DRIVER=offscreen   SDL's screen for a PC with no display
     ETM_TZ=UTC0                  the time zone: the game's C runtime keeps its offset, so a memory hash depends on it */
#include <stdlib.h>

__attribute__((constructor)) static void for_containers(void)
{
    const char *d = getenv("ETM_VIDEO_DRIVER"), *z = getenv("ETM_TZ");
    if (d && *d) setenv("SDL_VIDEO_DRIVER", d, 0);
    if (z && *z) setenv("TZ", z, 1);
}
