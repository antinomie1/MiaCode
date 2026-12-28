#version 440

// MajdataViewAlpha AlphaNoiseComposite, adapted from Phira-Pro ActiveBlock
// (GPL-3.0). Sample the scene before the common screen-effect chain.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 fragColor;
layout(binding = 1) uniform sampler2D grain;
layout(binding = 2) uniform sampler2D sceneTexture;
layout(binding = 3) uniform sampler2D masks;
layout(binding = 4) uniform sampler2D styles;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec4 frame;
};

const vec2 d = vec2(0.70703125);
const vec2 n = vec2(-0.70703125, 0.70703125);

vec4 scene(vec2 p) { return texture(sceneTexture, vec2(p.x, 1.0 - p.y)); }
float block(vec2 p) { return texture(grain, 1.0 - abs(fract(p * 0.5) * 2.0 - 1.0)).r; }
vec2 cell(vec2 p, vec2 size) { return (floor(p * size) + 0.5) / size; }

vec3 rgbToHsv(vec3 c)
{
    vec4 k = vec4(0.0, -1.0/3.0, 2.0/3.0, -1.0);
    vec4 p = mix(vec4(c.bg, k.wz), vec4(c.gb, k.xy), step(c.b, c.g));
    vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
    float delta = q.x - min(q.w, q.y);
    return vec3(abs(q.z + (q.w - q.y)/(6.0 * delta + 1e-10)), delta/(q.x + 1e-10), q.x);
}

vec3 hsvToRgb(vec3 c)
{
    vec3 p = abs(fract(c.xxx + vec3(1.0, 2.0/3.0, 1.0/3.0)) * 6.0 - 3.0);
    return c.z * mix(vec3(1.0), clamp(p - 1.0, 0.0, 1.0), c.y);
}

vec3 overlay(vec3 a, vec3 b)
{
    return mix(2.0 * a * b, 1.0 - 2.0 * (1.0 - a) * (1.0 - b), step(vec3(0.5), a));
}

void main()
{
    vec4 pixel = scene(uv);
    vec2 base = max(vec2(1.0), floor(frame.xy / 8.0));
    float fill = texture(masks, cell(uv, base)).r;
    float edge = texture(masks, cell(uv, base * 2.0)).g;
    float glow = texture(masks, uv).b;
    if (fill + edge + glow < 0.0001) {
        fragColor = pixel;
        return;
    }
    vec2 p = uv * vec2(2.13, 1.02);
    float warpTime = frame.z / 20.0 * 2.59;
    vec2 warp = d * (block(p + d * warpTime) - 0.5) + n * (block(p + n * warpTime) - 0.5);
    vec4 style = texture(styles, uv + warp * 0.1);
    style.rgb /= max(style.a, 0.00001);

    vec2 grains = uv * vec2(0.8, 0.3);
    float t = frame.z / 20.0 * 1.5;
    vec2 grid = frame.xy / 6.0;
    float a = block(cell(grains + d * t, grid));
    float b = block(cell(grains + n * t, grid));
    float average = (a + b) * 0.5;
    vec2 offset = d * (a - 0.5) + n * (b - 0.5);
    vec2 sceneUV = clamp(cell(uv, grid) + offset * 0.15, 0.0, 1.0);
    vec3 background = scene(cell(sceneUV, max(vec2(1.0), floor(frame.xy / 3.0)))).rgb;
    float spark = texture(grain, fract(uv * vec2(3.0, 1.2) + offset * 2.39)).g;
    vec3 light = spark * mix(style.rgb, vec3(1.0), 0.28490567) * average * 5.69;
    vec3 hsv = rgbToHsv(background) + light * 0.2;
    vec3 mixed = clamp(overlay(hsvToRgb(hsv), light), 0.0, 1.0);
    vec3 tint = mix(vec3(0.23549296), vec3(0.7132075), style.rgb) - average * 0.411;
    vec3 region = mix(tint, mixed, 0.667) * fill;
    float halo = (1.0 - fill - edge) * glow;
    region += mix(style.rgb, vec3(1.0), 0.33018857) * edge * 0.8;
    region += mix(style.rgb, vec3(1.0), 0.17924517) * halo * 0.8;
    float alpha = fill * 0.667 + edge * 0.8 + halo * 0.8;
    fragColor = vec4(region * style.a + pixel.rgb * (1.0 - alpha * style.a), pixel.a);
}
