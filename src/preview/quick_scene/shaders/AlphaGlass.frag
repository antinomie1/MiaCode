#version 440

layout(location = 0) in vec2 uv;
layout(location = 1) in vec3 surfaceNormal;
layout(location = 2) in vec2 edge;
layout(location = 3) in float motion;
layout(location = 4) in float thickness;
layout(location = 5) in vec4 shard;
layout(location = 6) in vec3 bevelNormal;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec4 pane; // intensity, time since impact, aspect ratio
    vec4 viewport;
};

float sat(float t) { return clamp(t, 0.0, 1.0); }
void main()
{
    vec3 normal = normalize(surfaceNormal);
    float side = edge.y;
    vec3 incident = normalize(vec3((uv - 0.5) * 0.35, -1.0));
    vec3 facing = normal.z < 0.0 ? -normal : normal;
    float roughness = sin(dot(uv, vec2(193.0, 257.0)) + shard.z * 97.0) * 0.5
        + sin(dot(uv, vec2(617.0, -439.0))) * 0.25;
    float edgeWidth = max(0.0012, fwidth(edge.x) * mix(1.2, 3.2, shard.z)) * (1.0 + roughness * 0.4);
    float bevel = 1.0 - smoothstep(0.0, edgeWidth, edge.x);
    float radius = length((uv - 0.5) * vec2(pane.z, 1.0));
    float cracked = smoothstep(radius, radius + 0.025, pane.y * 3.6) * sat(pane.x * 5.0);
    float seed = shard.z;
    vec2 slope = vec2(sin(seed * 51.0), cos(seed * 37.0)) * mix(0.025, 0.16, seed) * cracked;
    facing = normalize(facing + vec3(slope, 0.0) + bevelNormal * bevel * cracked * mix(0.7, 2.8, seed));
    float fresnel = 0.04 + 0.96 * pow(1.0 - sat(dot(-incident, facing)), 5.0);
    vec2 local = uv - 0.5 - shard.xy;
    vec2 branchAxis = vec2(cos(seed * 32.0), sin(seed * 32.0));
    float fissureDistance = abs(dot(local, branchAxis) + sin(dot(local, branchAxis.yx) * 91.0 + seed * 17.0) * 0.0008);
    float fissure = (1.0 - smoothstep(0.00015, 0.0008, fissureDistance))
        * sat(1.0 - length(local) / max(0.001, shard.w)) * step(0.55, seed);
    float glint = pow(sat(dot(reflect(incident, facing), normalize(vec3(-0.37, 0.24, 0.898)))), 48.0);
    float reflection = sat(cracked * (fresnel + bevel * 0.12 + fissure * 0.12)
        + motion * (side * 0.38 + glint * 0.38));
    float transmission = 1.0 - motion * 0.18 * side - reflection * 0.07;
    vec3 transmitted = refract(incident, facing, 1.0 / 1.52);
    float depth = max(thickness, (0.012 + 0.040 * sat(shard.w / 0.14)) * cracked * 0.65);
    vec2 bend = (transmitted.xy / max(0.15, abs(transmitted.z))
        - incident.xy / max(0.15, abs(incident.z))) * depth * vec2(1.0 / pane.z, 1.0);
    bend += slope * bevel * depth * 1.8;
    fragColor = vec4(clamp(uv + bend, 0.0, 1.0), reflection, transmission);
}
