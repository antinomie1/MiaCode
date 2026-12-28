#version 440

layout(location = 0) in vec2 position;
layout(location = 1) in vec2 texCoord;
layout(location = 0) out vec2 uv;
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

void main()
{
    // The chart's effect space is Y-up; QSG textures use top-left UVs.
    uv = vec2(texCoord.x, 1.0 - texCoord.y);
    gl_Position = qt_Matrix * vec4(position, 0.0, 1.0);
}
