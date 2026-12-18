// Gives an unmodified SDL3 program one virtual gamepad. Only for checks:
// launcher_e2e.py preloads it on Linux, inside its container. It reads
// "BBBS\n" lines (SDL button number, then 1 for pressed or 0 for released)
// from the pipe named in MCR_VIRTUAL_GAMEPAD, one for each empty event queue,
// so a press always lasts at least one frame.
#define _GNU_SOURCE
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

static void next_press(void) {
    static bool ready;
    static int commands = -1;
    static SDL_Joystick *stick;
    if (!ready && SDL_WasInit(SDL_INIT_GAMEPAD)) {
        ready = true;
        SDL_VirtualJoystickDesc pad;
        SDL_INIT_INTERFACE(&pad);
        pad.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        pad.naxes = SDL_GAMEPAD_AXIS_COUNT;
        pad.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        pad.name = "Virtual gamepad";
        const SDL_JoystickID id = SDL_AttachVirtualJoystick(&pad);
        const char *const pipe = getenv("MCR_VIRTUAL_GAMEPAD");
        if (id && pipe) {
            stick = SDL_OpenJoystick(id);
            commands = open(pipe, O_RDWR | O_NONBLOCK | O_CLOEXEC);
        }
    }
    char line[5];
    if (commands < 0 || read(commands, line, sizeof line) != (ssize_t)sizeof line)
        return;
    const bool pressed = line[3] == '1';
    line[3] = '\0';
    SDL_SetJoystickVirtualButton(stick, atoi(line), pressed);
}

bool SDL_PollEvent(SDL_Event *event) {
    static bool (*poll)(SDL_Event *);
    if (!poll)
        poll = (bool (*)(SDL_Event *))dlsym(RTLD_NEXT, "SDL_PollEvent");
    if (poll(event))
        return true;
    next_press();
    return false;
}
