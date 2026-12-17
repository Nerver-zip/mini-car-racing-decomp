#define MCR_GL_NO_ALIASES
#include "mcr/render/gl_api.hpp"

#include <SDL3/SDL_video.h>

namespace mcr::render::gl {
#define MCR_GL_DEFINE(type, name) type name = nullptr;
MCR_GL_FUNCTIONS(MCR_GL_DEFINE)
#undef MCR_GL_DEFINE

bool load(std::string *missing) {
    bool complete = true;
#define MCR_GL_LOAD(type, name)                                                                   \
    name = reinterpret_cast<type>(SDL_GL_GetProcAddress(#name));                                   \
    if (!name && complete) {                                                                       \
        complete = false;                                                                          \
        if (missing)                                                                               \
            *missing = #name;                                                                      \
    }
    MCR_GL_FUNCTIONS(MCR_GL_LOAD)
#undef MCR_GL_LOAD
    return complete;
}
} // namespace mcr::render::gl
