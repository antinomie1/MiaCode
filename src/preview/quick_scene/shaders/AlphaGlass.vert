#version 440

// MajdataViewAlpha AlphaGlassMesh: project the moving glass into an optical map.
layout(location = 0) in vec2 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texCoord;
layout(location = 3) in vec4 metadata;
layout(location = 4) in vec3 edgeDepth;
layout(location = 5) in vec2 bevel;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec3 surfaceNormal;
layout(location = 2) out vec2 edge;
layout(location = 3) out float motion;
layout(location = 4) out float thickness;
layout(location = 5) out vec4 shard;
layout(location = 6) out vec3 bevelNormal;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec4 pane; // intensity, time since impact, aspect ratio
    vec4 viewport;
};

float sat(float t) { return clamp(t, 0.0, 1.0); }
vec3 turn(vec3 v, vec3 axis, float s, float c)
{
    return v * c + cross(axis, v) * s + axis * dot(axis, v) * (1.0 - c);
}

void main()
{
    vec2 center = metadata.xy * vec2(pane.z, 1.0);
    float radius = length(center);
    vec2 outward = center / max(radius, 0.0001);
    float seed = metadata.z;
    float scatter = sat((pane.x - 0.3) / 0.7);
    float sinceImpact = max(0.0, pane.y - 0.13 - radius * 0.26);
    float kick = 1.0 - exp2(-sinceImpact * 44.0);
    float drift = sat(sinceImpact);
    motion = scatter * (kick * 0.72 + drift * 0.28);
    float impulse = mix(0.075, 0.032, sat(metadata.w * 7.0)) * mix(0.76, 1.27, seed);
    float travel = scatter * (impulse * kick + drift * 0.07) * mix(0.55, 2.1, scatter);
    float lift = scatter * (kick * mix(0.035, 0.135, seed) + drift * 0.035);
    vec2 direction = normalize(outward + (fract(seed * vec2(7.1, 19.3)) - 0.5) * 0.48);
    vec3 axis = vec3(normalize(vec2(-direction.y, direction.x)
        + (fract(seed * vec2(23.7, 3.17)) - 0.5) * 0.70), 0.0);
    float angle = motion * mix(-0.55, 0.60, fract(seed * 11.7));
    float s = sin(angle), c = cos(angle);
    vec3 local = turn(vec3(position * vec2(pane.z, 1.0), edgeDepth.z * motion), axis, s, c);
    surfaceNormal = turn(normal, axis, s, c);
    bevelNormal = turn(vec3(bevel, 0.0), axis, s, c);
    local.xy += center + direction * travel;
    local.z += lift;
    float w = 1.0 - local.z * 0.76;
    vec2 pixel = (vec2(local.x / pane.z, -local.y) + 0.5 * w) * viewport.xy;
    gl_Position = qt_Matrix * vec4(pixel, 0.0, w);
    gl_Position.z = 0.5 * w - local.z;
    uv = texCoord;
    edge = edgeDepth.xy;
    thickness = (0.012 + 0.040 * sat(metadata.w / 0.14)) * motion;
    shard = metadata;
}
