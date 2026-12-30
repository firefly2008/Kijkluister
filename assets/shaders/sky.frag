#version 440
// Lucht met tijdstip en weer (4.36, Apple TV-thema), zelf getekend. De waarden komen uit Weather::sky (weather.cpp).
// Bouwen na een wijziging: pyside6-qsb --glsl "100 es,120,150" --hlsl 50 --msl 12 -o sky.frag.qsb sky.frag
// SPDX-License-Identifier: GPL-2.0-or-later
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;
    float ratio;
    float sun;       // hoogte van de zon in graden, onder nul is het avond of nacht
    float across;    // plek van zon of maan, 0 = links, 1 = rechts
    float moon;      // maanstand, 0 = nieuw, 0.5 = vol
    float cloud;     // 0 = helder, 1 = dicht
    float rain;
    float snow;
    float fog;
    float storm;
};

float hash(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }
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

float stars(vec2 p) {
    vec2 g = p * 46.0, cell = floor(g);
    float r = hash(cell + 5.0);
    vec2 at = 0.2 + 0.6 * vec2(hash(cell + 11.0), hash(cell + 23.0));
    float twinkle = 0.7 + 0.3 * sin(time * (0.6 + r) + r * 40.0);
    return step(0.86, r) * smoothstep(0.15, 0.0, length(fract(g) - at)) * twinkle * (0.35 + 0.65 * hash(cell + 31.0));
}

// Eén laag regen of sneeuw: elke kolom valt op zijn eigen tempo
float streaks(vec2 p, float wide, float tall, float speed, float amount) {
    p.x += p.y * 0.12;
    float column = floor(p.x * wide), r = hash(vec2(column, 3.0));
    float y = p.y * tall - time * speed * (0.8 + 0.4 * r) + r * 20.0;
    float on = step(1.0 - amount, hash(vec2(column, floor(y))));
    float x = abs(fract(p.x * wide) - 0.5);
    return on * smoothstep(0.22, 0.0, x) * smoothstep(0.0, 0.5, fract(y)) * smoothstep(0.62, 0.5, fract(y));
}
float flakes(vec2 p, float size, float speed) {
    p.x += 0.03 * sin(time * 0.5 + p.y * 5.0);
    vec2 g = vec2(p.x, p.y - time * speed) * size, cell = floor(g);
    vec2 at = 0.25 + 0.5 * vec2(hash(cell + 2.0), hash(cell + 9.0));
    return step(0.72, hash(cell + 17.0)) * smoothstep(0.13, 0.02, length(fract(g) - at));
}

void main() {
    vec2 p = vec2(qt_TexCoord0.x * ratio, qt_TexCoord0.y);
    float day = smoothstep(-8.0, 12.0, sun);                              // van nacht naar volle dag
    float glow = smoothstep(-10.0, -1.0, sun) * smoothstep(16.0, 3.0, sun) * (1.0 - 0.75 * cloud);
    float night = 1.0 - smoothstep(-12.0, -3.0, sun);

    // Lucht: niet te licht, want er staat witte tekst op
    vec3 top = mix(vec3(0.010, 0.018, 0.050), vec3(0.07, 0.21, 0.46), day);
    vec3 low = mix(vec3(0.035, 0.055, 0.120), vec3(0.32, 0.50, 0.68), day);
    vec3 c = mix(top, low, pow(p.y, 1.3));
    c = mix(c, vec3(0.26, 0.16, 0.36), glow * 0.45 * smoothstep(0.0, 0.5, p.y));
    c = mix(c, vec3(0.92, 0.44, 0.20), glow * 0.75 * smoothstep(0.30, 0.95, p.y));

    // Zon overdag, maan en sterren 's nachts
    float clear = 1.0 - smoothstep(0.45, 0.95, max(cloud, fog));
    float height = 0.80 - 0.62 * sqrt(clamp(sun / 60.0, 0.0, 1.0));
    vec2 at = vec2(across * ratio, sun > -1.0 ? height + 0.10 * smoothstep(2.0, -1.0, sun) : 0.80);
    float ds = length(p - at), shine = smoothstep(-3.0, 1.0, sun);
    vec3 warm = mix(vec3(1.0, 0.55, 0.25), vec3(1.0, 0.93, 0.78), smoothstep(2.0, 25.0, sun));
    c += warm * shine * (0.75 * smoothstep(0.042, 0.032, ds) * clear + (0.10 + 0.22 * clear) * exp(-ds * 4.5));
    c += vec3(0.75, 0.82, 1.0) * stars(p) * night * (1.0 - smoothstep(0.75, 1.0, p.y));
    vec2 m = (p - vec2(across * ratio, 0.20 + 0.45 * (across - 0.5) * (across - 0.5))) / 0.040;
    float dm = length(m);
    if (night > 0.0) {
        float a = moon * 6.2831853, z = sqrt(max(0.0, 1.0 - dm * dm));
        float lit = smoothstep(-0.05, 0.15, m.x * sin(a) - z * cos(a));
        float full = 0.5 - 0.5 * cos(a);
        vec3 face = vec3(0.86, 0.87, 0.90) * (0.82 + 0.18 * noise(m * 2.5 + 7.0));
        c = mix(c, mix(c, face, lit), smoothstep(1.0, 0.94, dm) * night * clear);
        c += vec3(0.35, 0.42, 0.60) * 0.28 * full * exp(-dm * 0.16) * night * (0.3 + 0.7 * clear);
    }

    // Wolken: meer en grijzer naarmate het weer slechter is
    float t = time * 0.008;
    vec2 q = vec2(p.x * 1.25 + t, p.y * 2.3);
    float warp = fbm(q + vec2(t * 0.5, 2.0));
    float d = fbm(q * 1.4 + warp * 1.1 + vec2(t, -t * 0.2));
    float edge = mix(0.80, 0.18, cloud);
    float cover = smoothstep(edge, edge + 0.26, d) * smoothstep(0.0, 0.12, cloud);
    float light = smoothstep(0.35, 0.75, d + 0.35 * (warp - 0.5));
    float heavy = max(max(rain, storm), 0.0);
    vec3 dark = mix(vec3(0.048, 0.058, 0.092), vec3(0.24, 0.29, 0.37), day);
    vec3 pale = mix(vec3(0.120, 0.138, 0.195), vec3(0.62, 0.67, 0.74), day);
    vec3 puff = mix(dark, pale, light) * (1.0 - 0.45 * heavy);
    puff = mix(puff, vec3(0.85, 0.45, 0.32) * (0.45 + 0.55 * light), glow * 0.6);
    c = mix(c, mix(dark, puff, 0.6), smoothstep(0.65, 1.0, cloud) * 0.96);   // dicht wolkendek: geen blauwe gaten
    c = mix(c, puff, cover * 0.92);

    // Mist trekt in banen voorbij
    float bank = 0.55 + 0.45 * fbm(vec2(p.x * 0.9 - time * 0.015, p.y * 3.0 + time * 0.004));
    c = mix(c, mix(vec3(0.075, 0.085, 0.115), vec3(0.50, 0.54, 0.58), day), fog * min(1.0, bank * (0.85 + 0.4 * p.y)));

    float lum = mix(0.30, 0.55, day);
    float wet = streaks(p, 70.0, 2.2, 4.2, 0.55 * rain) + 0.6 * streaks(p + 3.7, 120.0, 3.2, 4.6, 0.6 * rain);
    c += vec3(0.62, 0.72, 0.88) * wet * lum * 0.38;
    float white = flakes(p, 12.0, 0.07) + 0.75 * flakes(p + 5.3, 20.0, 0.05) + 0.5 * flakes(p + 9.1, 32.0, 0.035);
    c += vec3(0.85, 0.90, 1.0) * white * snow * (0.30 + 0.22 * day);

    // Onweer: af en toe een zachte gloed achter de wolken, geen felle flitsen
    float beat = floor(time / 7.0), into = fract(time / 7.0) * 7.0;
    float bolt = step(0.45, hash(vec2(beat, 8.0))) * smoothstep(0.0, 0.25, into) * exp(-into * 2.2);
    c += vec3(0.55, 0.60, 0.95) * storm * bolt * 0.8 * exp(-2.2 * length(p - vec2(hash(vec2(beat, 4.0)) * ratio, 0.25)));

    c += (noise(qt_TexCoord0 * 913.0 + fract(time) * 50.0) - 0.5) / 255.0;   // geen strepen in de overgangen
    fragColor = vec4(c, 1.0) * qt_Opacity;
}
