#pragma once

namespace mcr::app::race::hd {

inline constexpr const char *vertex_shader = R"(#version 330 core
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

inline constexpr const char *fragment_shader = R"(#version 330 core
in vec2 vUv; in vec4 vColor; in vec2 vMap; in vec2 vExtra;
out vec4 oColor;
uniform sampler2D uTex;
uniform sampler2D uMask;   // r hides ground, g hides bridge level, b shaded, a covered by art
uniform vec4 uMaskRect;
uniform int uMode;
uniform int uFilter;       // 0 nearest, 1 bilinear, 2 bicubic, 3 mip mapped
uniform int uLayer;        // 0 always visible, 1 ground, 2 upper level
uniform float uSoft;       // half width of a smoothed mask edge, 0 for hard pixels
uniform int uBorder;       // keep the art continued past the edge of the course

vec4 cubic(sampler2D t, vec2 uv, float b, float c) {
    // General 16-sample cubic: b=1 is a B-spline, b=0 c=0.5 Catmull-Rom.
    vec2 size = vec2(textureSize(t, 0));
    vec2 p = uv * size - 0.5, f = fract(p);
    ivec2 base = ivec2(floor(p)), top = ivec2(size) - 1;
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
        for (int i = 0; i < 4; ++i)
        {
            ivec2 at = base + ivec2(i - 1, j - 1);
            // Car art wraps like the original address mask, everything else ends.
            at = uMode == 4 ? at & top : clamp(at, ivec2(0), top);
            sum += texelFetch(t, at, 0) * wx[i] * wy[j];
        }
    return sum;
}

vec4 sampleArt(vec2 uv) {
    if (uFilter == 0) {
        vec2 size = vec2(textureSize(uTex, 0));
        return textureLod(uTex, (floor(uv * size) + 0.5) / size, 0.0);
    }
    if (uFilter == 1) return textureLod(uTex, uv, 0.0);
    if (uFilter == 2) return clamp(cubic(uTex, uv, 0.0, 0.5), 0.0, 1.0);
    vec2 dx = dFdx(uv), dy = dFdy(uv);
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
        vec3 c = sampleArt(vUv).rgb;
        if (uBorder == 0) {
            vec2 p = (vMap - uMaskRect.xy) / uMaskRect.zw;
            c *= step(0.998, textureLod(uMask, p, 0.0).a);
        }
        oColor = vec4(c, 1.0);
    } else if (uMode == 1) {   // premultiplied sprite
        vec4 c = sampleArt(vUv) * vColor;
        if (uLayer != 0) c *= 1.0 - hidden(maskAt(vMap));
        oColor = c;
    } else if (uMode == 2) {   // solid shape with smooth edges: shadow, skid marks
        vec4 mask = maskAt(vMap);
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
        float shade = maskAt(vMap).b;
        vec3 c;
        if (vExtra.y > 0.5) c = sampleArt(vUv).rgb * mix((vExtra.x + 5.0) / 36.0, 10.0 / 36.0, shade);
        else c = vColor.rgb * mix(vExtra.x / 32.0, 5.0 / 32.0, shade);
        oColor = vec4(c, 1.0);
    } else if (uMode == 5) {   // glyph from a coverage texture
        float v = uFilter == 3 ? smoothstep(0.32, 0.68, cubic(uTex, vUv, 1.0, 0.0).r) : sampleArt(vUv).r;
        oColor = vColor * v;
    } else if (uMode == 6) {   // disc, uv in -1..1
        float r = length(vUv), w = fwidth(r);
        float a = 1.0 - smoothstep(1.0 - w, 1.0, r);
        oColor = vec4(vColor.rgb * (1.0 - 0.35 * clamp(dot(vUv, vec2(0.7)), -0.2, 1.0)), 1.0) * a;
    } else {                   // plain colour, premultiplied
        oColor = vColor;
    }
})";

} // namespace mcr::app::race::hd
