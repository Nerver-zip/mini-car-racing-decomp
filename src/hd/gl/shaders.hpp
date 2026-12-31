#pragma once

namespace mcr::hd::shaders {

inline constexpr const char *vertex = R"(#version 330 core
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aUv;
layout(location=2) in vec4 aColor;
layout(location=3) in vec2 aMap;
layout(location=4) in vec2 aExtra;
layout(location=5) in vec3 aWorld;
layout(location=6) in vec3 aNormal;
uniform vec4 uView; // origin and size in game pixels
out vec2 vUv;
out vec4 vColor;
out vec2 vMap;
out vec2 vExtra;
out vec3 vWorld;
out vec3 vNormal;
void main() {
    vec2 p = (aPos - uView.xy) / uView.zw * 2.0 - 1.0;
    gl_Position = vec4(p.x, -p.y, 0.0, 1.0);
    vUv = aUv;
    vColor = aColor;
    vMap = aMap;
    vExtra = aExtra;
    vWorld = aWorld;
    vNormal = aNormal;
})";

inline constexpr const char *fragment = R"(#version 330 core
in vec2 vUv;
in vec4 vColor;
in vec2 vMap;
in vec2 vExtra;
in vec3 vWorld;
in vec3 vNormal;
out vec4 oColor;

uniform sampler2D uTex;
uniform sampler2D uMask;       // r hides ground, g hides the bridge level, b is shaded
uniform sampler2D uGbufGeom;   // rg octahedral world normal, ba 16-bit normalized height Z
uniform sampler2D uGbufAlbedo; // rgb surface albedo, a specularity/gloss
uniform vec4 uMaskRect;
uniform int uMode;
uniform int uFilter;           // 0 nearest, 1 bilinear, 2 bicubic, 3 fine, 4 crisp, 5 trilinear
uniform int uLayer;            // 0 always visible, 1 ground, 2 bridge level
uniform float uSoft;           // half width of a smoothed mask edge, 0 for hard pixels

struct GpuLight {
    vec4 posRange;    // xyz = world pos, w = range
    vec4 colorSpec;   // rgb = color * intensity, w = spec scale
    vec4 dirInner;    // xyz = unit aim dir, w = cos(inner) or > 1.5 for point
    vec4 outerFlags;  // x = cos(outer), y = layer, z = ground, w = vehicles
};

layout(std140) uniform LightingBlock {
    vec4 uAmbient;       // rgb = open ambient, w = dynamic enabled (0/1)
    vec4 uShadeAmbient;  // rgb = shaded ambient, w = has gbuf (0/1)
    vec4 uSkyDir;        // xyz = unit sky/moon dir, w = ground dynamic scale
    vec4 uSkyColor;      // rgb = sky/moon color, w = vehicle exposure
    vec4 uCameraRow0;    // world -> map_x
    vec4 uCameraRow1;    // world -> map_y
    vec4 uGbufRect;      // origin_x, origin_y, map_width, map_height
    vec4 uGbufZ;         // z_min, z_max, most_shadow_steps, specular_strength
    vec4 uTone;          // exposure of the unlit course art, distance of lamps with one shadow
    ivec4 uCounts;       // x = ground lights, y = vehicle-only lights, z = total lights, w = flags
    GpuLight uLights[64];
};

const vec3 kViewDir = vec3(0.664463, -0.664463, 0.342020); // toward the parallel camera

ivec4 bounds;            // first and last texel that may be read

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
            // No wrapping: the course mask is read here for car faces too. Their art
            // repeats through its sampler, in enlarged().
            at = part ? clamp(at, bounds.xy, bounds.zw) : clamp(at, ivec2(0), top);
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
        vec2 near = floor(p - 0.5), f = p - 0.5 - near;
        vec2 at = near + 0.5 + clamp((f - 0.5) / w + 0.5, 0.0, 1.0);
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

vec4 maskFast(vec2 map) {
    vec2 uv = (map - uMaskRect.xy) / max(uMaskRect.zw, vec2(1.0));
    return textureLod(uMask, clamp(uv, vec2(0.0), vec2(1.0)), 0.0);
}

float hidden(vec4 mask) { return uLayer == 1 ? mask.r : uLayer == 2 ? mask.g : 0.0; }

float edgeCoverage(vec2 uv) {
    vec2 w = max(fwidth(uv), vec2(1e-5));
    vec2 a = clamp(uv / w + 0.5, 0.0, 1.0) * clamp((1.0 - uv) / w + 0.5, 0.0, 1.0);
    return a.x * a.y;
}

// ---- Dynamic 3D lighting helpers ------------------------------------------

vec3 decodeOct(vec2 e) {
    vec2 f = e * 2.0 - 1.0;
    vec3 n = vec3(f.x, f.y, 1.0 - abs(f.x) - abs(f.y));
    float t = clamp(-n.z, 0.0, 1.0);
    n.x += n.x >= 0.0 ? -t : t;
    n.y += n.y >= 0.0 ? -t : t;
    return normalize(n);
}

float decodeGbufZ(vec4 geom) {
    float zNorm = (geom.b * 255.0 * 256.0 + geom.a * 255.0) / 65535.0;
    return mix(uGbufZ.x, uGbufZ.y, zNorm);
}

vec2 worldToMap(vec3 p) {
    return vec2(dot(uCameraRow0.xyz, p) + uCameraRow0.w,
                dot(uCameraRow1.xyz, p) + uCameraRow1.w);
}

vec3 worldFromMapAndZ(vec2 map, float z) {
    float rx = map.x - uCameraRow0.w - uCameraRow0.z * z;
    float ry = map.y - uCameraRow1.w - uCameraRow1.z * z;
    vec2 A = uCameraRow0.xy;
    vec2 B = uCameraRow1.xy;
    float det = A.x * B.y - A.y * B.x;
    if (abs(det) < 1e-4) return vec3(0.0, 0.0, z);
    return vec3((rx * B.y - A.y * ry) / det, (A.x * ry - rx * B.x) / det, z);
}

float sampleHeightAtMap(vec2 map) {
    vec2 uv = (map - uGbufRect.xy) / max(uGbufRect.zw, vec2(1.0));
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) return uGbufZ.x;
    // Nearest texel fetch prevents blending high/low 8-bit height bytes across edges.
    ivec2 sz = textureSize(uGbufGeom, 0);
    ivec2 tc = clamp(ivec2(floor(uv * vec2(sz))), ivec2(0), sz - 1);
    return decodeGbufZ(texelFetch(uGbufGeom, tc, 0));
}

float lightAttenuation(float dist, float range) {
    float d = dist / max(range, 0.001);
    float win = clamp(1.0 - d * d * d * d, 0.0, 1.0);
    return (win * win) / (dist * dist + 0.36);
}

float spotFactor(GpuLight l, vec3 lightToPointDir) {
    if (l.dirInner.w > 1.5) return 1.0; // point light
    float c = dot(lightToPointDir, l.dirInner.xyz);
    return smoothstep(l.outerFlags.x, l.dirInner.w, c);
}

// Heightfield raymarch shadow test for dynamic spotlights: blocks light through solid walls,
// hills, piers, and buildings while letting ground headlights pass underneath overpass decks.
// The way is walked in parts of 0.12 units, so that no wall of that thickness is
// missed. Only a way too long for the most steps of the quality has longer parts.
// 1 on roads and other level ground, 0 on banks and walls. It looks at the shape around
// a place and not at the grain of its surface, which would leave hard outlines.
float levelGround(vec2 map) {
    const float reach = 10.0;
    vec2 mx = vec2(reach, 0.0), my = vec2(0.0, reach);
    vec3 across = worldFromMapAndZ(map + mx, sampleHeightAtMap(map + mx)) -
                  worldFromMapAndZ(map - mx, sampleHeightAtMap(map - mx));
    vec3 along = worldFromMapAndZ(map + my, sampleHeightAtMap(map + my)) -
                 worldFromMapAndZ(map - my, sampleHeightAtMap(map - my));
    vec3 n = cross(across, along);
    return smoothstep(0.85, 0.96, abs(n.z) / max(length(n), 1e-6));
}

// `height` is that of a point light above its road, and 0 for a headlight.
float shadowMarch(vec3 lightPos, vec3 lightDir, vec3 surfPos, float level, float lightLayer,
                  float height) {
    int most = int(uGbufZ.z + 0.5);
    if (most <= 0) return 1.0;
    vec3 delta = surfPos - lightPos;
    float dist = length(delta);
    if (dist < 0.28) return 1.0;
    int steps = clamp(int(ceil(dist / 0.12)), 2, most);
    float vis = 1.0;
    bool covered = false;
    for (int s = 0; s < 24; ++s) {
        if (s >= steps) break;
        float t = (float(s) + 0.5) / float(steps);
        vec3 q = lightPos + delta * t;
        vec2 qMap = worldToMap(q);
        float zSurf = sampleHeightAtMap(qMap);
        float excess = zSurf - q.z;
        if (excess > 0.05) {
            // An elevated overpass deck or overhead gantry/lamp mast hovers far above
            // the ground ray: let ground-layer headlights travel cleanly underneath it.
            if (lightLayer < 0.5 && (excess > 0.62 || (excess > 0.40 && maskFast(qMap).r > 0.5))) {
                covered = true;
                continue;
            }
            vis *= clamp(1.0 - smoothstep(0.05, 0.14, excess), 0.0, 1.0);
            if (vis < 0.02) return 0.0;
        }
    }
    // The map holds only the deck there, not the road and the wall under it. The lamp
    // tells where that road goes: it is about 0.08 above it and looks 0.09 down on it.
    // What lies below it is a bank behind its edge. Level ground may be that road after
    // a change of grade, so it has more room: roads fall up to 0.05 per unit from there.
    // A point light looks nowhere. Its road counts as level.
    if (covered) {
        float ahead = max(length(lightDir.xy), 0.1);
        float grade = lightDir.z / ahead + 0.09;
        float road = height > 0.0
                         ? lightPos.z - height
                         : lightPos.z - 0.08 + grade * dot(delta.xy, lightDir.xy) / ahead;
        float allowed = mix(-0.03 + 0.01 * dist, 0.02 + 0.05 * dist, level);
        vis *= 1.0 - smoothstep(0.0, 0.10, road - surfPos.z - allowed);
    }
    return vis;
}

// Turns art that is readable without headlights into night: moonlit ground dims to
// `exposure`, while lamp pools, lit windows and signs keep their light.
vec3 dimArt(vec3 srgb, float exposure) {
    vec3 v = pow(max(srgb, vec3(0.0)), vec3(2.2));
    float lit = smoothstep(0.04, 0.5, dot(v, vec3(0.299, 0.587, 0.114)));
    return pow(v * mix(exposure, 1.0, lit), vec3(1.0 / 2.2));
}

vec3 shadeGroundDynamic(vec3 bakedSrgb) {
    vec3 bakedLin = pow(max(bakedSrgb, vec3(0.0)), vec3(2.2));
    vec3 surfN = vec3(0.0, 0.0, 1.0);
    float surfZ = 0.0;
    vec3 albedoLin = max(bakedLin, vec3(0.08, 0.085, 0.10));
    float specGloss = 0.25;
    if (uShadeAmbient.w > 0.5) {
        vec2 gUv = (vMap - uGbufRect.xy) / max(uGbufRect.zw, vec2(1.0));
        if (gUv.x >= 0.0 && gUv.y >= 0.0 && gUv.x <= 1.0 && gUv.y <= 1.0) {
            ivec2 sz = textureSize(uGbufGeom, 0);
            ivec2 tc = clamp(ivec2(floor(gUv * vec2(sz))), ivec2(0), sz - 1);
            vec4 gC = texelFetch(uGbufGeom, tc, 0);
            surfZ = decodeGbufZ(gC);
            // Depth-aware bilinear blend of the 4 neighbouring octahedral normals removes
            // half-res faceting on gravel/asphalt while preserving crisp cliff & wall edges.
            vec2 gp = gUv * vec2(sz) - 0.5;
            ivec2 g0 = clamp(ivec2(floor(gp)), ivec2(0), sz - 1);
            ivec2 g1 = min(g0 + ivec2(1), sz - 1);
            vec2 gf = clamp(gp - floor(gp), vec2(0.0), vec2(1.0));
            vec4 g00 = texelFetch(uGbufGeom, g0, 0);
            vec4 g10 = texelFetch(uGbufGeom, ivec2(g1.x, g0.y), 0);
            vec4 g01 = texelFetch(uGbufGeom, ivec2(g0.x, g1.y), 0);
            vec4 g11 = texelFetch(uGbufGeom, g1, 0);
            float w00 = (1.0 - gf.x) * (1.0 - gf.y) * step(abs(decodeGbufZ(g00) - surfZ), 0.10);
            float w10 = gf.x * (1.0 - gf.y) * step(abs(decodeGbufZ(g10) - surfZ), 0.10);
            float w01 = (1.0 - gf.x) * gf.y * step(abs(decodeGbufZ(g01) - surfZ), 0.10);
            float w11 = gf.x * gf.y * step(abs(decodeGbufZ(g11) - surfZ), 0.10);
            surfN = normalize(decodeOct(g00.rg) * w00 + decodeOct(g10.rg) * w10 +
                              decodeOct(g01.rg) * w01 + decodeOct(g11.rg) * w11 +
                              decodeOct(gC.rg) * 0.001);
            // Lamps a few centimetres above the road would turn its fine grain into
            // deep folds. Level ground keeps a third of it.
            surfN.xy *= mix(1.0, 0.33, smoothstep(0.80, 0.97, surfN.z));
            surfN = normalize(surfN);
            vec4 a = textureLod(uGbufAlbedo, gUv, 0.0);
            // Blend true unlit albedo with detail from the full-res ground texture so sharp
            // road grain and markings shine through even inside deep map shadows.
            vec3 gbufAlb = pow(max(a.rgb, vec3(0.02)), vec3(2.2));
            float detailLuma = max(dot(bakedLin, vec3(0.299, 0.587, 0.114)), 0.001);
            vec3 detailRatio = clamp(bakedLin / detailLuma, vec3(0.55), vec3(1.55));
            albedoLin = mix(gbufAlb, gbufAlb * detailRatio, 0.35);
            specGloss = a.a;
        }
    }
    vec3 P = worldFromMapAndZ(vMap, surfZ);
    vec4 mask = maskFast(vMap);
    float level = uShadeAmbient.w > 0.5 ? levelGround(vMap) : 1.0;
    vec3 dyn = vec3(0.0);
    vec3 marchedFrom = vec3(1e6);
    float marchedVis = 1.0;
    int gCount = uCounts.x;
    for (int i = 0; i < 64; ++i) {
        if (i >= gCount) break;
        GpuLight l = uLights[i];
        vec3 toLight = l.posRange.xyz - P;
        float dist = length(toLight);
        if (dist >= l.posRange.w || dist < 1e-4) continue;
        vec3 L = toLight / dist;
        float spot = spotFactor(l, -L);
        if (spot <= 0.001) continue;
        float lLayer = l.outerFlags.y;
        // Layer separation: ground lights never bleed onto an overhead bridge deck,
        // and bridge lights never bleed onto a lower road far beneath the viaduct.
        if (lLayer >= -0.5) {
            if (lLayer < 0.5 && mask.r > 0.5 && P.z > l.posRange.z + 0.32) continue;
            if (lLayer > 0.5 && P.z < l.posRange.z - 0.36) continue;
        }
        float atten = lightAttenuation(dist, l.posRange.w);
        float energy = atten * spot;
        // The close glow of a car has no shadow test: its road hides the bank beside it.
        if (l.outerFlags.z > 1.5)
            energy *= 1.0 - smoothstep(0.12, 0.20, l.posRange.z - P.z - 0.12 * dist);
        if (energy <= 0.0015) continue;
        // Grazing road wrap allows low-angle headlights to illuminate flat asphalt smoothly
        // while keeping vertical walls/barriers/buildings crisply directional.
        float ndl = dot(surfN, L);
        float wrap = mix(0.0, 0.14, smoothstep(0.65, 0.95, surfN.z));
        float diff = clamp((ndl + wrap) / (1.0 + wrap), 0.0, 1.0);
        if (diff <= 0.001) continue;
        float vis = 1.0;
        if (l.dirInner.w < 1.5 && uShadeAmbient.w > 0.5) {
            // The two headlights of a car see almost the same: lower qualities ask once.
            if (distance(l.posRange.xyz, marchedFrom) >= uTone.y) {
                marchedVis =
                    shadowMarch(l.posRange.xyz, l.dirInner.xyz, P, level, lLayer, 0.0);
                marchedFrom = l.posRange.xyz;
            }
            vis = marchedVis;
            if (vis <= 0.005) continue;
        } else if (l.dirInner.w > 2.5 && uShadeAmbient.w > 0.5) {
            vis = shadowMarch(l.posRange.xyz, l.dirInner.xyz, P, level, lLayer, l.outerFlags.x);
            if (vis <= 0.005) continue;
        }
        vec3 H = normalize(L + kViewDir);
        float ndh = max(dot(surfN, H), 0.0);
        float shininess = mix(14.0, 88.0, specGloss);
        float spec = pow(ndh, shininess) * specGloss * l.colorSpec.w * uGbufZ.w * 0.36;
        dyn += l.colorSpec.rgb * (energy * vis) * (albedoLin * diff + vec3(spec));
    }
    dyn *= uSkyDir.w;
    // Soft highlight shoulder only on dynamic excess keeps unlit ground byte-faithful while
    // preventing overlapping headlights from clipping harshly to flat white.
    vec3 sumLin = bakedLin + dyn;
    vec3 compressed = sumLin / (1.0 + 0.68 * max(sumLin - 0.28, vec3(0.0)));
    float hasDyn = clamp(dot(dyn, vec3(10.0)), 0.0, 1.0);
    vec3 finalLin = mix(bakedLin, compressed, hasDyn);
    return clamp(pow(max(finalLin, vec3(0.0)), vec3(1.0 / 2.2)), 0.0, 1.0);
}

vec3 shadeVehicleDynamic(vec3 baseSrgb, float shade, float gloss) {
    vec3 baseLin = pow(max(baseSrgb, vec3(0.0)), vec3(2.2));
    vec3 N = length(vNormal) > 0.001 ? normalize(vNormal) : vec3(0.0, 0.0, 1.0);
    vec3 P = vWorld;
    float hemi = 0.52 + 0.48 * clamp(N.z, -1.0, 1.0);
    vec3 amb = mix(uAmbient.rgb, uShadeAmbient.rgb, shade) * hemi;
    // Cool directional moonlight key, darkened inside map shadows.
    vec3 skyL = normalize(uSkyDir.xyz);
    float skyVis = 1.0 - shade * 0.88;
    float skyDiff = max(dot(N, skyL), 0.0) * skyVis;
    vec3 skyH = normalize(skyL + kViewDir);
    float skySpec = pow(max(dot(N, skyH), 0.0), mix(14.0, 56.0, gloss)) * mix(0.05, 0.34, gloss) *
                    uGbufZ.w * skyVis;
    float fresnel = pow(1.0 - max(dot(N, kViewDir), 0.0), 3.0);
    vec3 rim = uSkyColor.rgb * (fresnel * mix(0.04, 0.24, gloss) * skyVis);

    vec3 diffAccum = amb + uSkyColor.rgb * skyDiff;
    vec3 specAccum = uSkyColor.rgb * skySpec + rim;

    int total = uCounts.z;
    for (int i = 0; i < 64; ++i) {
        if (i >= total) break;
        GpuLight l = uLights[i];
        if (l.outerFlags.w < 0.5) continue; // does not affect vehicles
        vec3 toLight = l.posRange.xyz - P;
        float dist = length(toLight);
        if (dist >= l.posRange.w || dist < 1e-4) continue;
        vec3 L = toLight / dist;
        float spot = spotFactor(l, -L);
        if (spot <= 0.001) continue;
        float lLayer = l.outerFlags.y;
        // Layer coherence: an overhead lamp on a bridge does not shine down through the deck
        // onto a car shaded underneath it, whereas ground headlights DO illuminate shaded cars!
        if (lLayer >= -0.5) {
            if (uLayer == 1 && lLayer > 0.5) continue;
            if (uLayer == 2 && lLayer < 0.5 && P.z > l.posRange.z + 0.35) continue;
        }
        float shadeGate = 1.0;
        if (shade > 0.5 && l.posRange.z > P.z + 0.55 && l.dirInner.w > 1.5) {
            shadeGate = 0.22; // high streetlamp above a bridge deck is mostly blocked under it
        }
        float atten = lightAttenuation(dist, l.posRange.w);
        float energy = atten * spot * shadeGate;
        if (energy <= 0.001) continue;
        float ndl = max(dot(N, L), 0.0);
        vec3 H = normalize(L + kViewDir);
        float ndh = max(dot(N, H), 0.0);
        float shininess = mix(12.0, 68.0, gloss);
        float spec = pow(ndh, shininess) * mix(0.06, 0.96, gloss) * l.colorSpec.w * uGbufZ.w *
                     (0.75 + 0.70 * fresnel);
        diffAccum += l.colorSpec.rgb * (energy * ndl * 1.28);
        specAccum += l.colorSpec.rgb * (energy * spec * 1.22);
    }
    // Several lamps close by level off instead of washing the paint out to white.
    float amount = dot(diffAccum, vec3(0.299, 0.587, 0.114));
    diffAccum /= 1.0 + 0.45 * max(amount - 1.2, 0.0);
    float glint = dot(specAccum, vec3(0.299, 0.587, 0.114));
    specAccum /= 1.0 + 1.6 * max(glint - 0.3, 0.0);
    vec3 lit = (baseLin * diffAccum + specAccum) * uSkyColor.w;
    // Filmic soft shoulder preserves rich paint saturation and crisp glossy highlights.
    lit = lit / (1.0 + 0.32 * lit);
    return clamp(pow(max(lit, vec3(0.0)), vec3(1.0 / 2.2)), 0.0, 1.0);
}

vec3 shadeSmokeDynamic(vec3 baseSrgb, float shade) {
    vec3 baseLin = pow(max(baseSrgb, vec3(0.0)), vec3(2.2));
    vec3 amb = mix(uAmbient.rgb, uShadeAmbient.rgb, shade) * 1.15 + uSkyColor.rgb * 0.45 * (1.0 - shade * 0.7);
    vec3 P = worldFromMapAndZ(vMap, vWorld.z);
    vec3 acc = amb;
    int total = min(uCounts.z, 24);
    for (int i = 0; i < 24; ++i) {
        if (i >= total) break;
        GpuLight l = uLights[i];
        vec3 toLight = l.posRange.xyz - P;
        float dist = length(toLight);
        if (dist >= l.posRange.w || dist < 1e-4) continue;
        float spot = spotFactor(l, -toLight / dist);
        if (spot <= 0.001) continue;
        acc += l.colorSpec.rgb * (lightAttenuation(dist, l.posRange.w) * spot * 0.55);
    }
    vec3 lit = baseLin * acc;
    lit = lit / (1.0 + 0.35 * lit);
    return clamp(pow(max(lit, vec3(0.0)), vec3(1.0 / 2.2)), 0.0, 1.0);
}

void main() {
    if (uMode == 0) {          // course art
        vec3 c = sampleArt(vUv).rgb;
        if (uAmbient.w > 0.5) {
            if (uTone.x != 1.0) c = dimArt(c, uTone.x);
            if (uCounts.x > 0) c = shadeGroundDynamic(c);
        }
        oColor = vec4(c, 1.0);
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
        vec3 col = uAmbient.w > 0.5 ? shadeSmokeDynamic(vColor.rgb, mask.b)
                                    : vColor.rgb * mix(1.0, 1.0 / 3.0, mask.b);
        oColor = vec4(col * a, a);
    } else if (uMode == 4) {   // car face, linear light or 3D dynamic night shading
        float shade = uLayer != 0 ? maskAt(vMap).b : 0.0;
        vec3 c;
        if (uAmbient.w > 0.5 && vExtra.x < 0.0) {
            // Dynamic lighting mode: vExtra.x encodes -1.0 - glossiness (0..1) so original
            // callers passing positive light levels (0..32) keep working unchanged.
            vec3 base = vExtra.y > 0.5 ? sampleArt(vUv).rgb : vColor.rgb;
            float gloss = clamp(-vExtra.x - 1.0, 0.0, 1.0);
            c = shadeVehicleDynamic(base, shade, gloss);
        } else {
            if (vExtra.y > 0.5) c = sampleArt(vUv).rgb * mix((vExtra.x + 5.0) / 36.0, 10.0 / 36.0, shade);
            else c = vColor.rgb * mix(vExtra.x / 32.0, 5.0 / 32.0, shade);
        }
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
    } else if (uMode == 11) {  // additive headlight lens flare or subtle atmospheric beam haze
        float vis = uLayer != 0 ? (1.0 - hidden(maskAt(vMap))) : 1.0;
        float glow = 0.0;
        if (vExtra.x < 0.5) {
            // Radial lens core + soft halo (uv in -1..1).
            float r = length(vUv);
            glow = (exp(-r * r * 7.5) + 0.35 * exp(-r * r * 2.2)) * smoothstep(1.0, 0.7, r);
        } else {
            // Tapered volumetric beam haze (uv.y along beam 0..1, uv.x across -1..1).
            float along = smoothstep(0.0, 0.08, vUv.y) * pow(clamp(1.0 - vUv.y, 0.0, 1.0), 2.4);
            float across = pow(clamp(1.0 - abs(vUv.x), 0.0, 1.0), 2.2);
            glow = along * across;
        }
        // Alpha 0 with GL_ONE / GL_ONE_MINUS_SRC_ALPHA yields pure additive blending.
        oColor = vec4(vColor.rgb * (vColor.a * glow * vis), 0.0);
    } else {                   // plain colour, premultiplied
        oColor = vColor;
    }
})";

} // namespace mcr::hd::shaders
