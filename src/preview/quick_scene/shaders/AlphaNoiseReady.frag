#version 440

// MajdataViewAlpha AlphaNoiseZone, adapted from Phira-Pro's DisabledBlock
// (GPL-3.0). Alpha zero under QSG's premultiplied blending is additive.
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 color;
layout(location = 2) in vec2 style;
layout(location = 0) out vec4 fragColor;
layout(binding = 1) uniform sampler2D grain;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec4 frame;
};

vec2 mirrorUv(vec2 p) { return 1.0 - abs(fract(p * 0.5) * 2.0 - 1.0); }

void main()
{
    vec3 light = color.rgb * color.a;
    if (style.y > 0.5) {
        vec2 d = vec2(0.70710678);
        vec2 n = vec2(-d.y, d.x);
        float shift = frame.z * 0.015;
        vec2 p = uv * vec2(0.5, 0.2);
        float a = texture(grain, mirrorUv(p + d * shift)).r;
        float b = texture(grain, mirrorUv(p + n * shift)).r;
        vec2 points = uv * vec2(3.0, 1.2) + (d * (a - 0.5) + n * (b - 0.5)) * 2.29;
        float spark = texture(grain, fract(points)).g * (a + b) * 0.5;
        light *= vec3(0.497, 0.13766898, 0.13766898) * 0.4
               + vec3(0.31132078, 0.077830195, 0.077830195) * spark * 3.5;
        light += vec3(style.x);
    }
    fragColor = vec4(light * frame.w, 0.0);
}
