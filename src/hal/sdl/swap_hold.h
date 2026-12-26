/* The swap that waits for the game's next update (sdl_video_gl.cpp, video_present; Mesa only).
 *
 * SDL_GL_SwapWindow waits for Mesa's threads to finish recording the frame: on a slow processor 7 ms, the game's thread idle. A present that drew much leaves its swap held:
 * the next update runs while they work, and the swap comes before the next frame is drawn. A frame ahead of its time is shown at the limiter's wait instead, right after the
 * present, so there nothing is later than without this. */
#ifndef OPENTONY_HAL_SWAP_HOLD_H
#define OPENTONY_HAL_SWAP_HOLD_H

#include <stdint.h>

namespace opentony {

const uint32_t kSwapHoldDraws = 1500;   /* a frame with fewer is shown at once: a loading picture may be the last one for seconds */

struct SwapHold {
    uint32_t usual_us = 0;              /* what a swap takes that did not wait for an update */
    uint32_t waits = 0;                 /* the limiter's waits since the present that left it held */

    void shown_early(uint32_t us) { usual_us = usual_us == 0 ? us : (usual_us * 7u + us) / 8u; }
    /* less each time: the measure is taken again before long */
    void shown_late() { usual_us -= usual_us / 64u; }
    void held() { waits = 0; }
    /* the limiter is about to wait: is there time for the swap? If not it stays held, and the frame begins on time. A second wait with nothing drawn between: a loop that only
     * waits, so the picture is shown whatever it takes */
    bool fits(uint32_t wait_us) { return ++waits > 1 || wait_us >= usual_us; }
};

} // namespace opentony

#endif
