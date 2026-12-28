#version 440

// MajdataViewAlpha, AlphaScreenEffects.shader + AlphaExtraFilters.cginc.
// Noise and scene transforms have already been composited into the source.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 fragColor;
layout(binding = 1) uniform sampler2D source;
layout(binding = 2) uniform sampler2D history1;
layout(binding = 3) uniform sampler2D history2;
layout(binding = 4) uniform sampler2D history3;
layout(binding = 5) uniform sampler2D glassMap;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec4 frame;         // pixel size, song time, opacity
    vec4 glow;          // Gaussian, neon, trail, bloom
    vec4 grade;         // brightness, saturation, contrast, rainbow
    vec4 interference;  // glitch, TV noise, shake (x,y)
    vec4 lens;          // distortion, ripple, phase, radial blur
    vec4 mosaic;        // split, pixelate, kaleidoscope, angle
    vec4 glass;         // shatter, phase, invert, posterize
    vec4 finish;        // vignette, gradient, hue, signed flash
    vec4 tint;
};

const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
float sat(float x) { return clamp(x, 0.0, 1.0); }
vec2 texel(vec2 p) { return vec2(p.x, 1.0 - p.y); }
vec3 readSource(vec2 p) { return texture(source, texel(p)).rgb; }

float chroma(vec3 c)
{
    return max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
}

vec2 distort(vec2 st, out float visibility, out float light, out vec4 optics)
{
    float aspect = frame.y / frame.x;
    vec2 p = (st - 0.5) * vec2(aspect, 1.0);
    visibility = 1.0;
    light = 0.0;
    optics = vec4(0.0);

    if (abs(lens.x) > 0.0001)
        p /= max(0.35, 1.0 + lens.x * 0.9 * dot(p, p));
    if (lens.y > 0.0001) {
        float radius = length(p);
        float extent = length(vec2(aspect, 1.0)) * 0.5;
        float front = mix(-0.10, extent + 0.10, fract(lens.z * 0.72));
        float band = (radius - front) / 0.105;
        float envelope = sat(1.0 - abs(band));
        float displacement = sin(band * 6.2831853) * envelope * envelope;
        p += p / max(0.0001, radius) * displacement * lens.y * smoothstep(0.0, 0.13, radius) * 0.017;
    }
    if (mosaic.z > 0.0001) {
        const float sector = 1.047197551;
        float angle = atan(p.y, p.x) - mosaic.w;
        float folded = abs(fract((angle + sector * 0.5) / sector) - 0.5) * sector;
        vec2 direction = vec2(cos(folded + mosaic.w), sin(folded + mosaic.w));
        p = mix(p, direction * length(p), mosaic.z);
    }
    if (glass.x > 0.0001) {
        vec2 surface = p / vec2(aspect, 1.0) + 0.5;
        vec4 pane = texture(glassMap, texel(surface));
        if (pane.a > 0.0) {
            vec2 bend = pane.xy - surface;
            optics = vec4(clamp(1.0 - pane.xy + bend * 6.0, 0.0, 1.0), pane.b, length(bend));
            p = (pane.xy - 0.5) * vec2(aspect, 1.0);
            light = pow(pane.b, 3.0) * 0.6;
        }
        visibility = pane.a;
        light += exp2(-length(p) * 31.0 - max(0.0, glass.y) * 57.0) * glass.x * 0.16;
    }
    st = p / vec2(aspect, 1.0) + 0.5;
    if (mosaic.x > 0.0001) {
        float band = floor(st.y * 8.0);
        st.x += (mod(band, 2.0) * 2.0 - 1.0) * mosaic.x * 0.065;
    }
    if (mosaic.y > 0.0001) {
        vec2 block = frame.xy * (1.0 + mosaic.y * mosaic.y * 19.0);
        st = (floor(st / block) + 0.5) * block;
    }
    return st;
}

vec3 mixTrail(vec2 st, vec3 center, vec3 color)
{
    vec3 first = texture(history1, texel(st)).rgb;
    vec3 second = texture(history2, texel(st)).rgb;
    vec3 third = texture(history3, texel(st)).rgb;
    float currentLight = dot(center, luma);
    float mask = sat(length(center - first) * 2.2 - 0.1)
        * sat((dot(first, luma) - 0.18) * 2.4 + chroma(first) * 1.5);
    float mask2 = sat((dot(second, luma) - currentLight) * 7.0 + length(center - second) * 1.5 - 0.14);
    float mask3 = sat((dot(third, luma) - currentLight) * 6.0 + length(center - third) * 1.3 - 0.16);
    color = mix(color, first, mask * glow.z * 0.98);
    color = mix(color, second, mask2 * glow.z * 0.78);
    return mix(color, third, mask3 * glow.z * 0.55);
}

vec3 extraSamples(vec2 st, vec3 color, vec4 optics)
{
    if (lens.w > 0.0001) {
        vec3 radial = vec3(0.0);
        for (int i = 0; i < 12; ++i) {
            radial += readSource(0.5 + (st - 0.5) * (1.0 - lens.w * 0.2 * float(i) / 11.0));
        }
        color = mix(color, radial / 12.0, lens.w);
    }
    if (glow.w > 0.0001) {
        vec3 halo = vec3(0.0);
        for (int i = 0; i < 8; ++i) {
            float angle = float(i) * 0.785398163;
            vec2 offset = vec2(cos(angle), sin(angle)) * frame.xy;
            halo += max(vec3(0.0), readSource(st + offset * 4.0) - 0.55);
            halo += max(vec3(0.0), readSource(st + offset * 10.0) - 0.55);
        }
        color += halo / 16.0 * glow.w * 1.4;
    }
    if (optics.z > 0.0001) {
        vec2 offset = (optics.xy - 0.5) * min(0.012, optics.w * 0.18);
        vec3 reflection = readSource(optics.xy) * 0.72 + readSource(optics.xy + offset) * 0.28;
        color = mix(color, reflection, optics.z);
    }
    return color;
}

float edgeMask(vec3 side, vec3 center, float lum)
{
    return sat(length(side - center) * 3.5) * sat((lum - dot(center, luma)) * 5.0)
        * sat((lum - 0.2) * 3.0 + chroma(side));
}

vec3 neon(vec2 st, vec3 center, vec3 color)
{
    vec2 delta = frame.xy * (6.0 + min(glow.y, 3.0) * 10.0);
    vec3 left = readSource(st - delta);
    vec3 right = readSource(st + delta);
    vec3 down = readSource(st + delta * vec2(0.25, -0.75));
    vec3 lum = vec3(dot(left, luma), dot(down, luma), dot(right, luma));
    vec3 mask = vec3(edgeMask(left, center, lum.x), edgeMask(down, center, lum.y), edgeMask(right, center, lum.z));
    float amount = sat(glow.y);
    return max(color * (1.0 - max(max(mask.x, mask.y), mask.z) * amount * 0.25),
               lum * mask * amount * 1.25);
}

void main()
{
    vec2 st = uv - interference.zw;
    float flicker = 0.0;
    if (interference.y > 0.0001) {
        float row = floor(fract(st.y + frame.z * 0.32) * 120.0);
        float hash = fract(sin(dot(vec2(row, floor(frame.z * 24.0)), vec2(12.9898, 78.233))) * 43758.5453);
        flicker = (hash - 0.5) * step(0.72, hash);
        st.x += flicker * interference.y * 0.045;
    }
    if (interference.x > 0.0001) {
        float band = step(0.72, fract(floor(st.y * 42.0) * 0.173 + frame.z * 5.0));
        st.x += (sin(st.y * 91.0 + frame.z * 37.0) * 0.012 + sin(frame.z * 71.0) * 0.006)
            * band * interference.x;
    }
    float visibility, light;
    vec4 optics;
    st = distort(st, visibility, light, optics);
    float inside = step(0.0, st.x) * step(st.x, 1.0) * step(0.0, st.y) * step(st.y, 1.0);
    st = clamp(st, 0.0, 1.0);
    vec3 center = readSource(st);
    vec3 color = center;
    if (glow.x > 0.0001) {
        vec2 delta = frame.xy * min(glow.x, 8.0);
        vec3 neighbours = readSource(st + vec2(delta.x, 0.0)) + readSource(st - vec2(delta.x, 0.0))
            + readSource(st + vec2(0.0, delta.y)) + readSource(st - vec2(0.0, delta.y));
        color = mix(center, center * 0.227027 + neighbours * 0.1945946, sat(glow.x));
    }
    if (glow.z > 0.001) color = mixTrail(st, center, color);
    color = extraSamples(st, color, optics);
    if (glow.y > 0.0001) color = neon(st, center, color);
    if (grade.w > 0.0001) {
        float hue = fract(atan(st.y - 0.5, st.x - 0.5) / 6.2831853 + 0.5 + frame.z * 0.18);
        vec3 palette = clamp(abs(fract(hue + vec3(0.0, 0.6667, 0.3333)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
        palette = palette * palette * (3.0 - 2.0 * palette);
        color = mix(color, color * (palette * 1.35 + 0.25), grade.w);
    }
    color = mix(color, vec3(dot(color, vec3(0.2125, 0.7154, 0.0721))), grade.y);
    color *= 1.0 + max(0.0, grade.x);
    color = mix(color, (color - 0.5) * (1.0 + max(0.0, grade.z)) + 0.5, sat(grade.z));
    if (interference.y > 0.0001) {
        float movingY = fract(uv.y + frame.z * 0.32);
        float line = pow(sat(0.5 + 0.5 * sin(movingY * 760.0)), 12.0);
        color += flicker * interference.y * 0.22;
        color *= 1.0 - line * interference.y * 0.38;
    }
    if (glass.w > 0.0001) {
        float levels = max(2.0, floor(mix(64.0, 3.0, glass.w)));
        color = floor(clamp(color, 0.0, 1.0) * levels + 0.5) / levels;
    }
    if (glass.z > 0.0001) color = mix(color, 1.0 - color, glass.z);
    color = color * visibility + light * vec3(0.80, 0.91, 1.0);
    if (finish.x > 0.0001) {
        float dist = length((uv - 0.5) * vec2(frame.y / frame.x, 1.0));
        float radius = mix(0.72, 0.0, finish.x);
        float mask = finish.y > 0.5
            ? (1.0 - smoothstep(radius, radius + 0.18, dist)) * (1.0 - smoothstep(0.95, 1.0, finish.x))
            : 1.0 - smoothstep(radius - 0.025, radius, dist);
        color *= mask;
    }
    if (abs(finish.z) > 0.0001) {
        const vec3 axis = vec3(0.57735);
        color = color * cos(finish.z) + cross(axis, color) * sin(finish.z)
            + axis * dot(axis, color) * (1.0 - cos(finish.z));
    }
    color = mix(color, finish.w >= 0.0 ? vec3(1.0) : vec3(0.0), abs(finish.w));
    color = mix(color, tint.rgb, tint.a);
    fragColor = vec4(color * inside, 1.0) * frame.w;
}
