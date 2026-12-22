#include "programs.hpp"

#include <stdexcept>
#include <string>

namespace mcr::hd {
namespace {

GLuint compile(GLenum kind, const char *source) {
    const auto shader = glCreateShader(kind);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok{};
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) return shader;
    char log[2048]{};
    glGetShaderInfoLog(shader, sizeof log, nullptr, log);
    glDeleteShader(shader);
    throw std::runtime_error(std::string("high-definition shader: ") + log);
}

} // namespace

GLuint make_program(const char *vertex, const char *fragment) {
    const auto first = compile(GL_VERTEX_SHADER, vertex);
    GLuint second = 0;
    try {
        second = compile(GL_FRAGMENT_SHADER, fragment);
    } catch (...) {
        glDeleteShader(first);
        throw;
    }
    const auto program = glCreateProgram();
    glAttachShader(program, first);
    glAttachShader(program, second);
    glLinkProgram(program);
    glDeleteShader(first);
    glDeleteShader(second);
    GLint ok{};
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        glDeleteProgram(program);
        throw std::runtime_error("a high-definition shader program does not link");
    }
    return program;
}

} // namespace mcr::hd
