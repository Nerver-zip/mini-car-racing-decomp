#pragma once

namespace mcr::hd::shaders {

inline constexpr const char *vertex = R"(#version 330 core
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aUv;
layout(location=2) in vec4 aColor;
layout(location=3) in vec2 aMap;
layout(location=4) in vec2 aExtra;
uniform vec4 uView; // origin and size in game pixels
out vec2 vUv; out vec4 vColor; out vec2 vMap; out vec2 vExtra;
void main() {
    vec2 p = (aPos - uView.xy) / uView.zw * 2.0 - 1.0;
    gl_Position = vec4(p.x, -p.y, 0.0, 1.0);
    vUv = aUv; vColor = aColor; vMap = aMap; vExtra = aExtra;
})";

inline constexpr const char *fragment = R"(#version 330 core
in vec2 vUv; in vec4 vColor; in vec2 vMap; in vec2 vExtra;
out vec4 oColor;
uniform sampler2D uTex;
uniform sampler2D uMask;   // r hides ground, g hides the bridge level, b is shaded
uniform vec4 uMaskRect;
uniform int uMode;
uniform int uFilter;       // 0 nearest, 1 bilinear, 2 bicubic, 3 fine, 4 crisp, 5 trilinear
uniform int uLayer;        // 0 always visible, 1 ground, 2 bridge level
uniform float uSoft;       // half width of a smoothed mask edge, 0 for hard pixels

ivec4 bounds;              // first and last texel that may be read

vec4 cubic(sampler2D t, vec2 uv, float b, float c) {
    // General 16-sample cubic: b=1 is a B-spline, b=0 c=0.5 Catmull-Rom.
    vec2 size = vec2(textureSize(t, 0));
    vec2 p = uv * size - 0.5, f = fract(p);
    ivec2 base = ivec2(floor(p)), top = ivec2(size) - 1;
    bool part = uMode == 9;
    vec4 wx, wy;
    for (int i = 0; i < 4; ++i) {
        vec2 x = abs(vec2(float(i - 1)) - f);
        vec2 near = ((12.0 - 9.0*b - 6.0*c)*x*x*x + (-18.0 + 12.0*b + 6.0*c)*x*x + (6.0 - 2.0*b)) / 6.0;
        vec2 far = ((-b - 6.0*c)*x*x*x + (6.0*b + 30.0*c)*x*x + (-12.0*b - 48.0*c)*x + (8.0*b + 24.0*c)) / 6.0;
        vec2 w = mix(near, far, step(1.0, x));
        wx[i] = w.x; wy[i] = w.y;
    }
    vec4 sum = vec4(0.0);
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i) {
            ivec2 at = base + ivec2(i - 1, j - 1);
            // Car art wraps like the original address mask, everything else ends.
            at = uMode == 4 ? at & top : part ? clamp(at, bounds.xy, bounds.zw)
                                              : clamp(at, ivec2(0), top);
            sum += texelFetch(t, at, 0) * wx[i] * wy[j];
        }
    return sum;
}

// Catmull-Rom from nine filtered reads: neighbours of one sign share a read.
vec4 enlarged(vec2 uv) {
    if (uMode == 9) return clamp(cubic(uTex, uv, 0.0, 0.5), 0.0, 1.0); // may not read beyond bounds
    vec2 size = vec2(textureSize(uTex, 0));
    vec2 p = uv * size, at = floor(p - 0.5) + 0.5, f = p - at;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), middle = 1.0 - w0 - w3;
    vec2 a = (at - 1.0) / size, b = (at + w2 / middle) / size, c = (at + 2.0) / size;
    vec4 sum = (textureLod(uTex, vec2(a.x, a.y), 0.0) * w0.x + textureLod(uTex, vec2(b.x, a.y), 0.0) * middle.x +
                textureLod(uTex, vec2(c.x, a.y), 0.0) * w3.x) * w0.y;
    sum += (textureLod(uTex, vec2(a.x, b.y), 0.0) * w0.x + textureLod(uTex, vec2(b.x, b.y), 0.0) * middle.x +
            textureLod(uTex, vec2(c.x, b.y), 0.0) * w3.x) * middle.y;
    sum += (textureLod(uTex, vec2(a.x, c.y), 0.0) * w0.x + textureLod(uTex, vec2(b.x, c.y), 0.0) * middle.x +
            textureLod(uTex, vec2(c.x, c.y), 0.0) * w3.x) * w3.y;
    return clamp(sum, 0.0, 1.0);
}

vec4 sampleArt(vec2 uv) {
    vec2 size = vec2(textureSize(uTex, 0));
    if (uFilter == 0) return textureLod(uTex, (floor(uv * size) + 0.5) / size, 0.0);
    if (uFilter == 1) return textureLod(uTex, uv, 0.0);
    if (uFilter == 2) return enlarged(uv);
    if (uFilter == 4) {        // square original pixels with one smooth output pixel between them
        vec2 p = uv * size, w = clamp(fwidth(p), 1e-4, 1.0);
        vec2 at = floor(p) + clamp((fract(p) - 0.5) / w + 0.5, 0.0, 1.0);
        // Moves the bilinear blend to the pixel border.
        vec2 near = floor(p - 0.5), f = p - 0.5 - near;
        at = near + 0.5 + clamp((f - 0.5) / w + 0.5, 0.0, 1.0);
        return textureLod(uTex, at / size, 0.0);
    }
    if (uFilter == 5) return texture(uTex, uv);
    vec2 dx = dFdx(uv), dy = dFdy(uv);
    // Samples of an enlarged picture would only blur it. Cubic keeps its detail.
    if (max(length(dx * size), length(dy * size)) < 1.0) return enlarged(uv);
    return 0.25 * (texture(uTex, uv + 0.125*dx + 0.375*dy, -1.0) +
                   texture(uTex, uv - 0.375*dx + 0.125*dy, -1.0) +
                   texture(uTex, uv - 0.125*dx - 0.375*dy, -1.0) +
                   texture(uTex, uv + 0.375*dx - 0.125*dy, -1.0));
}

vec4 maskAt(vec2 map) {
    vec2 p = map - uMaskRect.xy;
    if (uSoft == 0.0)
        return texelFetch(uMask, clamp(ivec2(floor(p)), ivec2(0), ivec2(uMaskRect.zw) - 1), 0);
    // A B-spline rounds the stair steps of the one-bit mask before the threshold.
    vec4 m = cubic(uMask, p / uMaskRect.zw, 1.0, 0.0);
    m.rgb = smoothstep(0.5 - uSoft, 0.5 + uSoft, m.rgb);
    return m;
}

float hidden(vec4 mask) { return uLayer == 1 ? mask.r : uLayer == 2 ? mask.g : 0.0; }

float edgeCoverage(vec2 uv) {
    vec2 w = max(fwidth(uv), vec2(1e-5));
    vec2 a = clamp(uv / w + 0.5, 0.0, 1.0) * clamp((1.0 - uv) / w + 0.5, 0.0, 1.0);
    return a.x * a.y;
}

void main() {
    if (uMode == 0) {          // course art
        oColor = vec4(sampleArt(vUv).rgb, 1.0);
    } else if (uMode == 1) {   // premultiplied sprite
        vec4 c = sampleArt(vUv) * vColor;
        if (uLayer != 0) {
            vec4 mask = maskAt(vMap);
            c *= 1.0 - hidden(mask);
            if (vExtra.x > 0.5) c.rgb *= mix(1.0, 1.0 / 3.0, mask.b);
        }
        oColor = c;
    } else if (uMode == 2) {   // solid shape with smooth edges: shadow, skid marks
        vec4 mask = uLayer != 0 ? maskAt(vMap) : vec4(0.0);
        float hide = hidden(mask);
        if (vExtra.x > 0.5) hide = max(hide, mask.b);
        float a = vColor.a * (1.0 - hide) * (uSoft == 0.0 ? 1.0 : edgeCoverage(vUv));
        oColor = vec4(vColor.rgb * a, a);
    } else if (uMode == 3) {   // smoke ribbon: x across 0..32, noise row in y
        vec4 mask = maskAt(vMap);
        float noise = texture(uTex, vec2(vUv.x / 32.0, vUv.y / 256.0)).r;
        float fall = clamp((132.0 - abs(vUv.x * 8.0 - 128.0)) * 4.0, 0.0, 255.0) / 256.0;
        float a = clamp(noise * fall * vExtra.x * 2.0, 0.0, 1.0) * (1.0 - hidden(mask));
        oColor = vec4(vColor.rgb * mix(1.0, 1.0 / 3.0, mask.b) * a, a);
    } else if (uMode == 4) {   // car face, linear light from the original levels
        float shade = uLayer != 0 ? maskAt(vMap).b : 0.0;
        vec3 c;
        if (vExtra.y > 0.5) c = sampleArt(vUv).rgb * mix((vExtra.x + 5.0) / 36.0, 10.0 / 36.0, shade);
        else c = vColor.rgb * mix(vExtra.x / 32.0, 5.0 / 32.0, shade);
        oColor = vec4(c, 1.0) * vColor.a;
    } else if (uMode == 5) {   // letters and lines from a coverage texture
        float v;
        if (uSoft > 0.0 && uFilter == 2) {
            // Steeper edges, but thin half-covered strokes keep some weight.
            v = clamp(cubic(uTex, vUv, 0.3333, 0.3333).r, 0.0, 1.0);
            float s = max(uSoft * 1.2, 0.05);
            v = mix(v, smoothstep(0.5 - s, 0.5 + s, v), 0.75);
        } else v = sampleArt(vUv).r;
        oColor = vColor * v;
    } else if (uMode == 6) {   // disc, uv in -1..1
        float r = length(vUv), w = fwidth(r);
        float a = 1.0 - smoothstep(1.0 - w, 1.0, r);
        oColor = vec4(vColor.rgb * clamp(0.72 - 0.45 * dot(vUv, vec2(0.7)), 0.2, 0.9), 1.0) * a;
    } else if (uMode == 8) {   // course preview: opacity in red, moment in green
        vec2 size = vec2(textureSize(uTex, 0)), p = vUv * size - 0.5, f = fract(p);
        ivec2 base = ivec2(floor(p));
        // Clear pixels have no moment, so the strongest neighbour decides.
        float best = -1.0, moment = 0.0;
        for (int i = 0; i < 4; ++i) {
            ivec2 d = ivec2(i & 1, i >> 1);
            vec4 t = texelFetch(uTex, clamp(base + d, ivec2(0), ivec2(size) - 1), 0);
            vec2 w = mix(1.0 - f, f, vec2(d));
            float v = t.r * (w.x * w.y + 0.001);
            if (v > best) { best = v; moment = t.g; }
        }
        float a = clamp(uSoft > 0.0 ? cubic(uTex, vUv, 0.3333, 0.3333).r
                                    : texelFetch(uTex, ivec2(vUv * size), 0).r, 0.0, 1.0);
        bool grey = (vExtra.x >= moment) != (vExtra.y > 0.5);
        vec3 line = vec3(8.0 / 31.0, 17.0 / 63.0, (grey ? 8.0 : 27.0) / 31.0);
        oColor = vec4(mix(line, vec3(1.0), grey ? vMap.x : vMap.y), 1.0) * a;
    } else if (uMode == 9) {   // sprite whose neighbours in the picture must not show
        vec2 size = vec2(textureSize(uTex, 0));
        bounds = ivec4(floor(vMap * size + 0.01), ceil(vExtra * size - 0.01) - 1.0);
        vec2 uv = uFilter == 2 ? vUv : clamp(vUv, vMap + 0.5 / size, vExtra - 0.5 / size);
        oColor = sampleArt(uv) * vColor;
    } else if (uMode == 10) {  // soft enlargement of a tiny picture
        oColor = cubic(uTex, vUv, 1.0, 0.0) * vColor;
    } else {                   // plain colour, premultiplied
        oColor = vColor;
    }
})";

} // namespace mcr::hd::shaders
