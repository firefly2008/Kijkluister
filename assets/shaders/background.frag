#version 440
// Bewegende achtergronden van Kijkluister (4.30), zelf getekend: geen download, geen rechten van anderen.
// Bouwen na een wijziging: pyside6-qsb --glsl "100 es,120,150" --hlsl 50 --msl 12 -o background.frag.qsb background.frag
// SPDX-License-Identifier: GPL-2.0-or-later
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;
    float ratio;
    int scene;
};

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 5; ++i) { v += a * noise(p); p = p * 2.03 + vec2(17.3, 9.1); a *= 0.5; }
    return v;
}

vec3 aurora(vec2 p) {
    vec3 c = mix(vec3(0.02, 0.05, 0.12), vec3(0.01, 0.02, 0.05), p.y);
    for (int i = 0; i < 3; ++i) {
        float n = float(i), t = time * (0.05 + 0.015 * n);
        float base = 0.52 - 0.11 * n + 0.16 * (fbm(vec2(p.x * (0.9 + 0.3 * n) + t, n * 7.0 + t * 0.5)) - 0.5) * 2.0;
        float d = base - p.y;                                   // boven de onderrand van het gordijn
        float rays = 0.45 + 0.55 * fbm(vec2(p.x * 9.0 + n * 3.0 - t * 2.0, t * 1.5));
        float curtain = smoothstep(-0.035, 0.02, d) * exp(-max(d, 0.0) * (4.0 + n)) * rays;
        vec3 tint = mix(vec3(0.10, 0.85, 0.45), vec3(0.45, 0.20, 0.85), clamp(d * 2.6 + 0.12 * n, 0.0, 1.0));
        c += tint * curtain * (0.75 - 0.15 * n);
    }
    // Heuvels onderaan
    float hill = 0.86 + 0.07 * (fbm(vec2(p.x * 2.2, 3.0)) - 0.5) * 2.0;
    return mix(c, vec3(0.008, 0.012, 0.022), smoothstep(hill - 0.004, hill + 0.004, p.y));
}

vec3 sea(vec2 p) {
    float horizon = 0.42;
    vec3 sky = mix(vec3(0.05, 0.08, 0.20), vec3(0.62, 0.30, 0.22), pow(clamp(p.y / horizon, 0.0, 1.0), 2.2));
    sky += vec3(0.30, 0.16, 0.10) * fbm(vec2(p.x * 1.6 + time * 0.012, p.y * 7.0)) * smoothstep(0.0, horizon, p.y);
    vec2 sun = vec2(ratio * 0.68, horizon - 0.035);
    float ds = length(p - sun);
    sky += vec3(1.0, 0.62, 0.30) * (smoothstep(0.045, 0.036, ds) + 0.35 * exp(-ds * 7.0));
    if (p.y < horizon) return sky;
    float depth = 1.0 / (p.y - horizon + 0.035);
    vec2 w = vec2((p.x - ratio * 0.5) * depth * 0.55, depth * 1.7);
    float h = fbm(vec2(w.x * 2.0, w.y * 3.0 - time * 0.35)) + 0.5 * fbm(vec2(w.x * 4.0 + time * 0.18, w.y * 6.0 - time * 0.5));
    vec3 c = mix(vec3(0.03, 0.08, 0.16), vec3(0.16, 0.20, 0.30), smoothstep(0.45, 1.05, h));
    c = mix(c, vec3(0.45, 0.25, 0.22), 0.7 * exp(-(p.y - horizon) * 11.0));
    float path = exp(-abs(p.x - sun.x) * (5.0 - 3.0 * (p.y - horizon)));
    return c + vec3(1.0, 0.58, 0.30) * path * smoothstep(0.70, 1.0, h) * 0.8;
}

vec3 lights(vec2 p) {
    vec3 c = mix(vec3(0.05, 0.03, 0.09), vec3(0.02, 0.05, 0.10), p.y) + 0.10 * vec3(0.5, 0.25, 0.6) * fbm(p * 1.8 + time * 0.03);
    for (int i = 0; i < 26; ++i) {
        float n = float(i), r1 = hash(vec2(n, 1.0)), r2 = hash(vec2(n, 2.0)), r3 = hash(vec2(n, 3.0));
        float size = 0.035 + 0.11 * r3;
        vec2 at = vec2(fract(r1 + time * (0.0025 + 0.004 * r2)) * (ratio + 0.4) - 0.2,
                       fract(r2 - time * (0.003 + 0.005 * r3)) * 1.4 - 0.2 + 0.03 * sin(time * 0.3 + n));
        float d = length(p - at);
        float disc = smoothstep(size, size * 0.80, d) * (0.65 + 0.35 * smoothstep(size * 0.5, size, d));
        vec3 tint = r1 < 0.4 ? vec3(1.0, 0.62, 0.28) : r1 < 0.7 ? vec3(0.95, 0.35, 0.50) : vec3(0.35, 0.60, 1.0);
        c += tint * disc * (0.10 + 0.13 * r2) * (0.7 + 0.3 * sin(time * (0.2 + 0.3 * r1) + n * 2.0));
    }
    return c;
}

vec3 clouds(vec2 p) {
    float t = time * 0.02;
    vec2 q = vec2(p.x * 1.3 + t, p.y * 2.4);
    float warp = fbm(q + vec2(t * 0.6, 0.0));
    float d = fbm(q * 1.5 + warp * 1.2 + vec2(t, -t * 0.3));
    vec3 sky = mix(vec3(0.07, 0.13, 0.30), vec3(0.42, 0.30, 0.42), p.y);
    vec3 cloud = mix(vec3(0.24, 0.22, 0.36), vec3(0.95, 0.66, 0.55), smoothstep(0.45, 0.85, d + 0.22 * (warp - 0.5)));
    return mix(sky, cloud, smoothstep(0.40, 0.72, d));
}

void main() {
    vec2 p = vec2(qt_TexCoord0.x * ratio, qt_TexCoord0.y);
    vec3 c = scene == 1 ? sea(p) : scene == 2 ? clouds(p) : scene == 3 ? lights(p) : aurora(p);
    c += (hash(qt_TexCoord0 * 913.0 + fract(time)) - 0.5) / 255.0;   // geen strepen in de overgangen
    fragColor = vec4(c, 1.0) * qt_Opacity;
}
