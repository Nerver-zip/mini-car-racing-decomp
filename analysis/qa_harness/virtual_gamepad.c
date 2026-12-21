// Linux-only SDL3 test fixture. The launcher and game read distinct FIFOs
// so the background launcher cannot consume an input intended for the game.
// Legacy BBBS (button number and state) addresses pad 0. New commands:
//   + slot    attach,   - slot    detach
//   B slot button 0|1,  A slot axis raw_value     (-32768..32767)
// One newline-terminated command per event pump. No host input injection.
#define _GNU_SOURCE
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { max_pads = 4 };
struct Pad {
    int slot;
    SDL_JoystickID id;
    SDL_Joystick *stick;
};

static struct Pad pads[max_pads];
static int commands = -1, report = -1;
static const char *program;

static bool SDLCALL rumble(void *data, Uint16 low, Uint16 high) {
    struct Pad *pad = data;
    if (report >= 0)
        dprintf(report, "%s rumble %d %u %u\n", program, pad->slot, low, high);
    return true;
}

static void connect_pad(int slot) {
    struct Pad *pad = &pads[slot];
    if (pad->stick)
        return;
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.vendor_id = 0x1209;
    desc.product_id = 0x4d43;
    desc.axis_mask = (1U << SDL_GAMEPAD_AXIS_COUNT) - 1;
    desc.button_mask = (1U << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    desc.name = "Virtual gamepad";
    desc.userdata = pad;
    desc.Rumble = rumble;
    pad->slot = slot;
    pad->id = SDL_AttachVirtualJoystick(&desc);
    if (!pad->id)
        return;
    pad->stick = SDL_OpenJoystick(pad->id);
    if (!pad->stick)
        return;
    // At the virtual joystick API a released trigger is the minimum.
    SDL_SetJoystickVirtualAxis(pad->stick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    SDL_SetJoystickVirtualAxis(pad->stick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    if (report >= 0)
        dprintf(report, "%s connected %d %u\n", program, slot, pad->id);
}

static void setup(void) {
    char path[PATH_MAX];
    const ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (n < 0)
        return;
    path[n] = '\0';
    const bool game = strcmp(strrchr(path, '/') + 1, "mini-car-racing") == 0;
    program = game ? "game" : "launcher";
    const char *fifo = getenv(game ? "MCR_VIRTUAL_GAMEPAD_GAME" : "MCR_VIRTUAL_GAMEPAD");
    if (!fifo)
        return;
    commands = open(fifo, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (commands < 0)
        return;
    const char *log = getenv("MCR_VIRTUAL_GAMEPAD_LOG");
    if (log)
        report = open(log, O_APPEND | O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
    connect_pad(0);
}

static void next_command(void) {
    static bool ready;
    if (!ready && SDL_WasInit(SDL_INIT_GAMEPAD)) {
        ready = true;
        setup();
    }
    if (commands < 0)
        return;
    char line[64];
    for (size_t i = 0; i < sizeof(line); ++i) {
        if (read(commands, &line[i], 1) != 1)
            return;
        if (line[i] != '\n')
            continue;
        line[i] = '\0';
        int slot = 0, index = 0, value = 0;
        char op = 'B';
        int fields = 4;
        if (i == 4 && line[0] >= '0' && line[0] <= '9') {
            value = line[3] == '1';
            line[3] = '\0';
            index = atoi(line);
        } else {
            fields = sscanf(line, "%c %d %d %d", &op, &slot, &index, &value);
        }
        if (fields < 2 || slot < 0 || slot >= max_pads)
            return;
        struct Pad *pad = &pads[slot];
        if (op == '+') {
            connect_pad(slot);
        } else if (op == '-' && pad->stick) {
            SDL_CloseJoystick(pad->stick);
            SDL_DetachVirtualJoystick(pad->id);
            pad->stick = NULL;
            if (report >= 0)
                dprintf(report, "%s disconnected %d\n", program, slot);
        } else if (fields == 4 && pad->stick) {
            if (op == 'B')
                SDL_SetJoystickVirtualButton(pad->stick, index, value != 0);
            if (op == 'A' && value >= -32768 && value <= 32767)
                SDL_SetJoystickVirtualAxis(pad->stick, index, (Sint16)value);
        }
        return;
    }
}

bool SDL_PollEvent(SDL_Event *event) {
    static bool (*poll)(SDL_Event *);
    if (!poll)
        poll = (bool (*)(SDL_Event *))dlsym(RTLD_NEXT, "SDL_PollEvent");
    if (poll(event))
        return true;
    next_command();
    return false;
}

bool SDL_WaitEventTimeout(SDL_Event *event, Sint32 timeout) {
    static bool (*wait)(SDL_Event *, Sint32);
    if (!wait)
        wait = (bool (*)(SDL_Event *, Sint32))dlsym(RTLD_NEXT, "SDL_WaitEventTimeout");
    next_command();
    return wait(event, timeout);
}
