#pragma once

#include <SDL3/SDL_hints.h>

namespace mcr::platform {

// Call before SDL_Init(SDL_INIT_VIDEO).
//
// On X11, SDL 3.4 hears every click twice, through XInput2 and as a core event,
// and drops the second by comparing it with the last serial only. When a window
// manager that focuses on click replays a short click, such as a touchpad tap,
// both reach the program: 12 clicks became 20 under Openbox. Without XInput2
// there is one event. Nothing here uses pens, gestures or relative motion.
inline void set_video_hints() { (void)SDL_SetHint("SDL_VIDEO_X11_XINPUT2", "0"); }

} // namespace mcr::platform
