#version 440

layout(location = 0) in vec2 vTexCoord;
layout(location = 1) in float vOpacity;
layout(location = 2) in float vWave;
layout(location = 3) in float vAbsWave;
layout(location = 4) in float vEffect;

layout(location = 5) in vec3 vTint;

layout(location = 0) out vec4 fragColor;

layout(binding = 1) uniform sampler2D source;

// Footprint-aware 4-sample supersample. The QSG export path can't carry
// a CPU-built mip chain (createTextureFromImage gives back a level-0
// QSGTexture and the runtime mip request was reverted in beta20 due to
// the Intel UMD GenerateMips crash), so heavy minification — taps spawn
// from ~1 px and grow, against a 122 px source — would alias badly with
// a single bilinear tap. fwidth(uv) gives the screen-space derivative
// of the UV, which scales naturally with minification: a rotated-grid
// 4-sample average across that footprint averages more source detail
// the smaller the sprite is drawn, and collapses to (effectively) a
// single sample when the sprite is at or above source resolution.
vec4 sampleFootprintAverage(sampler2D tex, vec2 uv)
{
    vec2 r = fwidth(uv) * 0.25;
    vec4 c0 = texture(tex, uv + vec2( r.x,  r.y));
    vec4 c1 = texture(tex, uv + vec2(-r.x,  r.y));
    vec4 c2 = texture(tex, uv + vec2( r.x, -r.y));
    vec4 c3 = texture(tex, uv + vec2(-r.x, -r.y));
    return (c0 + c1 + c2 + c3) * 0.25;
}

// Adapted from MajdataViewAlpha NoteColorTint. Recolour chromatic detail,
// retaining white edges and dark contours, including for a grey target.
vec3 tintNote(vec3 original, vec3 target)
{
    float value = max(original.r, max(original.g, original.b));
    float saturation = 1.0 - min(original.r, min(original.g, original.b)) / max(value, 0.0001);
    float level = max(target.r, max(target.g, target.b));
    float chroma = 1.0 - min(target.r, min(target.g, target.b)) / max(level, 0.0001);
    float luma = dot(original, vec3(0.299, 0.587, 0.114));
    float guard = smoothstep(0.04, 0.16, value);
    float detail = 0.35 * (1.0 - level);
    float brightness = clamp(value * level + detail * (value - 0.5), 0.0, 1.0);
    vec3 hue = mix(vec3(1.0), target / max(level, 0.0001), saturation);
    vec3 tint = mix(original, hue * brightness, guard * smoothstep(0.05, 0.25, saturation));
    float grey = clamp(luma * level * 2.0 + detail * (luma - 0.5), 0.0, 1.0);
    return mix(mix(original, vec3(grey), guard), tint, smoothstep(0.05, 0.20, chroma));
}

void main()
{
    if (vOpacity <= 0.0) {
        fragColor = vec4(0.0);
        return;
    }

    vec4 texel = sampleFootprintAverage(source, vTexCoord);
    if (texel.a <= 0.0) {
        fragColor = vec4(0.0);
        return;
    }

    vec3 color = texel.rgb / texel.a;

    if (vEffect < 0.0) {
        color = tintNote(color, vTint);
    } else if (vEffect > 2.5) {
        color = vec3(dot(color, vec3(0.299, 0.587, 0.114)));
    } else if (vEffect > 1.5) {
        float brightness = 0.95 + max(vWave * 0.65, 0.0);
        float contrast = 1.0 + min(vWave * -0.55, 0.0);
        color *= brightness;
        color = vec3(0.5) + (color - vec3(0.5)) * contrast;
    } else if (vEffect > 0.5) {
        float brightness = 0.95 + vAbsWave * 0.5;
        color *= brightness;
    }

    color = clamp(color, 0.0, 1.0);
    fragColor = vec4(color * texel.a, texel.a) * vOpacity;
}
