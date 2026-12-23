#include "mcr/hd/gpu_network.hpp"

#include "programs.hpp"

#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <string>
#include <string_view>

namespace mcr::hd {
namespace {

// Channels are kept four to a texel, in 16 slices. A texel stands for every
// second pixel both ways, so a slice takes four layers: one run of the shader
// then makes 2x2 pixels, and reads the weights once for all of them. Reading
// them is what takes the time on NVIDIA cards. A ring of zeros is around it all.
constexpr int channels = 64, slices = channels / 4, taps = 9, pixels = 4;
constexpr std::size_t matrix = 16;

// The numbers in the weights of one pass.
constexpr std::size_t block(int at_once) {
    return static_cast<std::size_t>(at_once) * (taps * slices * matrix + 2 * 4);
}
constexpr int halved(int size) { return (size + 1) / 2 + 2; } // with the ring

constexpr const char *vertex = R"(#version 330 core
void main() { gl_Position = vec4(gl_VertexID == 1 ? 3 : -1, gl_VertexID == 2 ? 3 : -1, 0, 1); }
)";
// One pass over `read` slices. All steps are written out: with arrays and loops
// for them a GTX 1060 took three times as long.
std::string convolve(int at_once, int read) {
    const auto text = [](int value) { return std::to_string(value); };
    const auto each = [&](auto &&line) {
        std::string lines;
        for (int i = 0; i < at_once * pixels; ++i) lines += line(i, text(i));
        return lines;
    };
    const auto count = text(at_once);
    std::string source = "#version 330 core\n"
                         "uniform sampler2DArray from;\n"
                         "uniform ivec2 size;\n"
                         "layout(std140) uniform Weights { mat4 w[" + text(at_once * taps * slices) +
                         "]; vec4 bias[" + count + "]; vec4 slope[" + count + "]; };\n" + R"(
vec4 bent(vec4 v, vec4 s, ivec2 at) {
    return any(greaterThanEqual(at, size)) ? vec4(0) : max(v, 0.0) + min(v, 0.0) * s;
}
)";
    source += each([](int, const std::string &n) {
        return "layout(location = " + n + ") out vec4 result" + n + ";\n";
    });
    source += "void main() {\nivec2 at = ivec2(gl_FragCoord.xy);\n"
              "if (any(equal(at, ivec2(0))) || any(greaterThan(at, (size + 1) / 2))) {\n" +
              each([](int, const std::string &n) { return "result" + n + " = vec4(0);\n"; }) +
              "return;\n}\nmat4 m;\n" +
              each([&](int i, const std::string &n) {
                  return "vec4 sum" + n + " = bias[" + text(i / pixels) + "];\n";
              }) +
              "for (int s = 0; s < " + text(read) + "; ++s) {\n";
    for (int i = 0; i < 16; ++i) { // the 2x2 pixels and those around them
        const int x = i % 4 + 1, y = i / 4 + 1;
        source += "vec4 near" + text(i) + " = texelFetch(from, ivec3(at + ivec2(" +
                  text(x / 2 - 1) + ", " + text(y / 2 - 1) + "), s * 4 + " +
                  text(y % 2 * 2 + x % 2) + "), 0);\n";
    }
    for (int i = 0; i < at_once * taps; ++i) {
        const int t = i % taps;
        source += "m = w[" + text(i * read) + " + s];\n";
        for (int p = 0; p < pixels; ++p)
            source += "sum" + text(i / taps * pixels + p) + " += m * near" +
                      text((t / 3 + p / 2) * 4 + t % 3 + p % 2) + ";\n";
    }
    source += "}\n" + each([&](int i, const std::string &n) {
        return "result" + n + " = bent(sum" + n + ", slope[" + text(i / pixels) +
               "], at * 2 - 2 + ivec2(" + text(i % 2) + ", " + text(i / 2 % 2) + "));\n";
    });
    return source + "}\n";
}
constexpr const char *finish = R"(#version 330 core
uniform sampler2DArray from;
uniform sampler2DArray original;
uniform int scale;
out vec4 result;
vec4 read(sampler2DArray picture, ivec2 at, int slice) {
    return texelFetch(picture, ivec3(at / 2 + 1, slice * 4 + at.y % 2 * 2 + at.x % 2), 0);
}
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy), within = at % scale;
    at /= scale;
    int part = within.y * scale + within.x;
    vec3 more;
    for (int c = 0; c < 3; ++c) {
        int i = c * scale * scale + part;
        more[c] = read(from, at, i / 4)[i % 4];
    }
    result = vec4(clamp(read(original, at, 0).rgb + more, 0.0, 1.0), 1.0);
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

GpuNetwork::GpuNetwork(int at_once) : at_once_(at_once) {
    if (!at_once_) {
        // Fewer weights in a pass suit NVIDIA, fewer passes suit Intel.
        const std::string_view vendor(reinterpret_cast<const char *>(glGetString(GL_VENDOR)));
        GLint size = 0;
        glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &size);
        const bool small = static_cast<std::size_t>(size) < block(2) * sizeof(float);
        at_once_ = small || vendor.find("NVIDIA") != std::string_view::npos ? 1 : 2;
    }
    for (const bool wide : {false, true}) {
        auto &program = convolve_[wide];
        program = make_program(vertex, convolve(at_once_, wide ? slices : 1).c_str());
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
    std::vector<float> data(block(at_once_));
    for (const auto &layer : network.layers) {
        const int read = (layer.in + 3) / 4;
        for (int first = 0; first < layer.out; first += 4 * at_once_) {
            std::ranges::fill(data, 0.0F);
            for (int o = 0; o < 4 * at_once_ && first + o < layer.out; ++o) {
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
                const auto end = data.size() - static_cast<std::size_t>(8 * at_once_ - o);
                data[end] = layer.bias[out];
                data[end + static_cast<std::size_t>(4 * at_once_)] =
                    layer.slope.empty() ? 1.0F : layer.slope[out];
            }
            GLuint buffer = 0;
            glGenBuffers(1, &buffer);
            glBindBuffer(GL_UNIFORM_BUFFER, buffer);
            glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(float)),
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
    input_ = picture(GL_TEXTURE_2D_ARRAY, GL_RGBA32F, halved(width_), halved(height_), pixels);
    for (auto &id : features_)
        id = picture(GL_TEXTURE_2D_ARRAY, GL_RGBA16F, halved(width_), halved(height_),
                     slices * pixels);
    output_ = picture(GL_TEXTURE_2D, GL_RGBA8, width_ * scale, height_ * scale, 1);
    check("reserve memory");
}

Raster GpuNetwork::run(const Network &network, const Raster &rgb, std::stop_token stop) {
    const auto &prepared = prepare(network);
    const int scale = network.scale;
    resize(rgb.width, rgb.height, scale);

    const int across = halved(rgb.width), down = halved(rgb.height);
    std::vector<float> texels(static_cast<std::size_t>(across) * static_cast<std::size_t>(down) *
                              pixels * 4U);
    for (int y = 0; y < rgb.height; ++y)
        for (int x = 0; x < rgb.width; ++x) {
            const int layer = y % 2 * 2 + x % 2;
            const int texel = (layer * down + y / 2 + 1) * across + x / 2 + 1;
            std::copy_n(rgb.at(x, y), 3, texels.data() + static_cast<std::size_t>(texel) * 4U);
        }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, input_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, across, down, pixels, GL_RGBA, GL_FLOAT,
                    texels.data());

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glBindVertexArray(arrays_);
    for (const auto state : {GL_BLEND, GL_DEPTH_TEST, GL_CULL_FACE, GL_SCISSOR_TEST,
                             GL_FRAMEBUFFER_SRGB})
        glDisable(state);
    glViewport(0, 0, across, down);
    std::vector<GLenum> outputs(static_cast<std::size_t>(at_once_ * pixels));
    std::iota(outputs.begin(), outputs.end(), GLenum{GL_COLOR_ATTACHMENT0});
    glDrawBuffers(at_once_ * pixels, outputs.data());
    GLuint from = input_;
    std::size_t pass = 0, next = 0;
    for (const auto &layer : network.layers) {
        if (stop.stop_requested()) return {};
        const auto program = convolve_[layer.in > 4];
        glUseProgram(program);
        glUniform2i(glGetUniformLocation(program, "size"), rgb.width, rgb.height);
        glBindTexture(GL_TEXTURE_2D_ARRAY, from);
        for (int first = 0; first < layer.out; first += 4 * at_once_) {
            for (int i = 0; i < at_once_ * pixels; ++i)
                glFramebufferTextureLayer(GL_FRAMEBUFFER, outputs[static_cast<std::size_t>(i)],
                                          features_[next], 0, first / 4 * pixels + i);
            glBindBufferBase(GL_UNIFORM_BUFFER, 0, prepared.weights[pass++]);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glFlush(); // lets the desktop draw in between
        from = features_[next];
        next ^= 1U;
    }
    for (std::size_t i = 1; i < outputs.size(); ++i)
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
