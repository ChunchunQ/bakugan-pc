// [nobkfps] This game's frame rate fixes (NEW_PORT.md 40; GRAPHICS.md 56, 59, 60).
#include "nobk_fps.h"

#include <rex/cvar.h>

REXCVAR_DEFINE_BOOL(nobk_fence_sleep, true, "Nobk", "The render thread sleeps while it waits for the graphics card instead of burning a core");

// 1. The wait for the card (find_fencewait.py, 29 Dec 2026).
NOBK_FENCE_WAIT(sub_8265A180, 10896, 8)

// 2. The game's own limiter (sub_823B4F30 waits for 1/29.97 s between two steps): looked at with the frame rate row.
// 3. REGPU_VBLANK_ON_WAIT: off, the game does one fixed step per picture.
