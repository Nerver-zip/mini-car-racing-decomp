#include "mcr/hd/gpu_network.hpp"

#include "programs.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace mcr::hd {
namespace {

// Channels are kept four to a texel, 16 slices to a picture. One pass makes
// four slices. Pictures have a border of zeros, as the network expects.
constexpr int channels = 64, slices = channels / 4, at_once = 4, taps = 9;
constexpr std::size_t matrix = 16, block = (at_once * taps * slices * matrix + 2 * at_once * 4);

constexpr const char *vertex = R"(#version 330 core
void main() { gl_Position = vec4(gl_VertexID == 1 ? 3 : -1, gl_VertexID == 2 ? 3 : -1, 0, 1); }
)";
constexpr const char *convolve = R"(
uniform sampler2DArray from;
uniform ivec2 size;
layout(std140) uniform Weights { mat4 w[576]; vec4 bias[4]; vec4 slope[4]; };
layout(location = 0) out vec4 result[4];
vec4 bent(vec4 v, vec4 s) { return max(v, 0.0) + min(v, 0.0) * s; }
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    vec4 a = bias[0], b = bias[1], c = bias[2], d = bias[3];
    if (any(equal(at, ivec2(0))) || any(greaterThan(at, size))) {
        for (int i = 0; i < 4; ++i) result[i] = vec4(0);
        return;
    }
    for (int s = 0; s < SLICES; ++s)
        for (int t = 0; t < 9; ++t) {
            vec4 v = texelFetch(from, ivec3(at + ivec2(t % 3, t / 3) - 1, s), 0);
            int i = t * SLICES + s;
            a += w[i] * v;
            b += w[9 * SLICES + i] * v;
            c += w[18 * SLICES + i] * v;
            d += w[27 * SLICES + i] * v;
        }
    result[0] = bent(a, slope[0]);
    result[1] = bent(b, slope[1]);
    result[2] = bent(c, slope[2]);
    result[3] = bent(d, slope[3]);
}
)";
constexpr const char *finish = R"(#version 330 core
uniform sampler2DArray from;
uniform sampler2DArray original;
uniform int scale;
out vec4 result;
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy), within = at % scale;
    at = at / scale + 1;
    int part = within.y * scale + within.x;
    vec3 more;
    for (int c = 0; c < 3; ++c) {
        int i = c * scale * scale + part;
        more[c] = texelFetch(from, ivec3(at, i / 4), 0)[i % 4];
    }
    result = vec4(clamp(texelFetch(original, ivec3(at, 0), 0).rgb + more, 0.0, 1.0), 1.0);
}
)";

GLuint picture(GLenum target, GLenum format, int width, int height, int depth) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(target, id);
    if (target == GL_TEXTURE_2D_ARRAY)
        glTexImage3D(target, 0, static_cast<GLint>(format), width, height, depth, 0, GL_RGBA,
                     GL_FLOAT, nullptr);
    else
        glTexImage2D(target, 0, static_cast<GLint>(format), width, height, 0, GL_RGBA, GL_FLOAT,
                     nullptr);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, 0);
    return id;
}

void check(const char *what) {
    if (const auto error = glGetError(); error != GL_NO_ERROR)
        throw std::runtime_error(std::string("the graphics card could not ") + what + " (error " +
                                 std::to_string(error) + ")");
}

} // namespace

GpuNetwork::GpuNetwork() {
    GLint size = 0, outputs = 0;
    glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &size);
    glGetIntegerv(GL_MAX_DRAW_BUFFERS, &outputs);
    if (static_cast<std::size_t>(size) < block * sizeof(float) || outputs < at_once)
        throw std::runtime_error("the graphics driver is too limited to prepare art");
    for (const bool wide : {false, true}) {
        const auto source = std::string("#version 330 core\nconst int SLICES = ") +
                            (wide ? "16;" : "1;") + convolve;
        auto &program = convolve_[wide];
        program = make_program(vertex, source.c_str());
        glUniformBlockBinding(program, glGetUniformBlockIndex(program, "Weights"), 0);
    }
    finish_ = make_program(vertex, finish);
    glUseProgram(finish_);
    glUniform1i(glGetUniformLocation(finish_, "original"), 1);
    glGenVertexArrays(1, &arrays_);
    glGenFramebuffers(1, &framebuffer_);
    check("start");
}

GpuNetwork::~GpuNetwork() {
    for (const auto &network : prepared_)
        glDeleteBuffers(static_cast<GLsizei>(network.weights.size()), network.weights.data());
    const std::array textures{input_, output_, features_[0], features_[1]};
    glDeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
    glDeleteFramebuffers(1, &framebuffer_);
    glDeleteVertexArrays(1, &arrays_);
    for (const auto program : {convolve_[0], convolve_[1], finish_}) glDeleteProgram(program);
}

const GpuNetwork::Prepared &GpuNetwork::prepare(const Network &network) {
    for (const auto &known : prepared_)
        if (known.network == &network) return known;
    if (network.channels != channels || 3 * network.scale * network.scale > channels)
        throw std::runtime_error("a network of an unknown shape");
    Prepared result{&network, {}};
    std::vector<float> data(block);
    for (const auto &layer : network.layers) {
        const int read = (layer.in + 3) / 4;
        for (int first = 0; first < layer.out; first += 4 * at_once) {
            std::ranges::fill(data, 0.0F);
            for (int o = 0; o < 4 * at_once && first + o < layer.out; ++o) {
                const auto out = static_cast<std::size_t>(first + o);
                for (int i = 0; i < layer.in; ++i)
                    for (int t = 0; t < taps; ++t) {
                        const int m = (o / 4 * taps + t) * read + i / 4;
                        data[static_cast<std::size_t>(m) * matrix +
                             static_cast<std::size_t>(i % 4 * 4 + o % 4)] =
                            layer.weights[(out * static_cast<std::size_t>(layer.in) +
                                           static_cast<std::size_t>(i)) * taps +
                                          static_cast<std::size_t>(t)];
                    }
                const auto end = at_once * taps * slices * matrix + static_cast<std::size_t>(o);
                data[end] = layer.bias[out];
                data[end + 4 * at_once] = layer.slope.empty() ? 1.0F : layer.slope[out];
            }
            GLuint buffer = 0;
            glGenBuffers(1, &buffer);
            glBindBuffer(GL_UNIFORM_BUFFER, buffer);
            glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(block * sizeof(float)),
                         data.data(), GL_STATIC_DRAW);
            result.weights.push_back(buffer);
        }
    }
    return prepared_.emplace_back(std::move(result));
}

void GpuNetwork::resize(int width, int height, int scale) {
    if (width <= width_ && height <= height_ && scale == scale_) return;
    width_ = std::max(width, width_), height_ = std::max(height, height_), scale_ = scale;
    const std::array old{input_, output_, features_[0], features_[1]};
    glDeleteTextures(static_cast<GLsizei>(old.size()), old.data());
    input_ = picture(GL_TEXTURE_2D_ARRAY, GL_RGBA32F, width_ + 2, height_ + 2, 1);
    for (auto &id : features_)
        id = picture(GL_TEXTURE_2D_ARRAY, GL_RGBA16F, width_ + 2, height_ + 2, slices);
    output_ = picture(GL_TEXTURE_2D, GL_RGBA8, width_ * scale, height_ * scale, 1);
    check("reserve memory");
}

Raster GpuNetwork::run(const Network &network, const Raster &rgb, std::stop_token stop) {
    const auto &prepared = prepare(network);
    const int scale = network.scale;
    resize(rgb.width, rgb.height, scale);

    std::vector<float> texels(static_cast<std::size_t>(rgb.width + 2) *
                              static_cast<std::size_t>(rgb.height + 2) * 4U);
    for (int y = 0; y < rgb.height; ++y)
        for (int x = 0; x < rgb.width; ++x)
            std::copy_n(rgb.at(x, y), 3, texels.data() + ((y + 1) * (rgb.width + 2) + x + 1) * 4);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, input_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, rgb.width + 2, rgb.height + 2, 1, GL_RGBA,
                    GL_FLOAT, texels.data());

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glBindVertexArray(arrays_);
    for (const auto state : {GL_BLEND, GL_DEPTH_TEST, GL_CULL_FACE, GL_SCISSOR_TEST,
                             GL_FRAMEBUFFER_SRGB})
        glDisable(state);
    glViewport(0, 0, rgb.width + 2, rgb.height + 2);
    constexpr std::array<GLenum, at_once> outputs{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1,
                                                  GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3};
    glDrawBuffers(at_once, outputs.data());
    GLuint from = input_;
    std::size_t pass = 0, next = 0;
    for (const auto &layer : network.layers) {
        if (stop.stop_requested()) return {};
        const auto program = convolve_[layer.in > 4];
        glUseProgram(program);
        glUniform2i(glGetUniformLocation(program, "size"), rgb.width, rgb.height);
        glBindTexture(GL_TEXTURE_2D_ARRAY, from);
        for (int first = 0; first < layer.out; first += 4 * at_once) {
            for (int i = 0; i < at_once; ++i)
                glFramebufferTextureLayer(GL_FRAMEBUFFER, outputs[static_cast<std::size_t>(i)],
                                          features_[next], 0, first / 4 + i);
            glBindBufferBase(GL_UNIFORM_BUFFER, 0, prepared.weights[pass++]);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glFlush(); // lets the desktop draw in between
        from = features_[next];
        next ^= 1U;
    }
    for (std::size_t i = 1; i < at_once; ++i)
        glFramebufferTexture2D(GL_FRAMEBUFFER, outputs[i], GL_TEXTURE_2D, 0, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, output_, 0);
    glDrawBuffers(1, outputs.data());
    const int width = rgb.width * scale, height = rgb.height * scale;
    glViewport(0, 0, width, height);
    glUseProgram(finish_);
    glUniform1i(glGetUniformLocation(finish_, "scale"), scale);
    glBindTexture(GL_TEXTURE_2D_ARRAY, from);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, input_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(width) *
                                    static_cast<std::size_t>(height) * 4U);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
    glActiveTexture(GL_TEXTURE0);
    check("prepare a picture");
    Raster result(width, height, 3);
    for (std::size_t i = 0; i < result.data.size() / 3U; ++i)
        for (std::size_t c = 0; c < 3U; ++c)
            result.data[3U * i + c] = static_cast<float>(bytes[4U * i + c]) / 255.0F;
    return result;
}

} // namespace mcr::hd
