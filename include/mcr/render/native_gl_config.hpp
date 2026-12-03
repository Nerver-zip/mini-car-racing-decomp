#pragma once

#include <SDL3/SDL.h>

namespace mcr::render {

// Set these before creating an OpenGL window: EGL chooses its native surface
// configuration at window creation, and cannot change its depth later.
inline bool configure_native_gl() {
    (void)SDL_SetHint(SDL_HINT_OPENGL_FORCE_SRGB_FRAMEBUFFER, "skip");
    return SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3) &&
           SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE) &&
           SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1) &&
           SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
}

}  // namespace mcr::render
