#version 440

layout(location = 0) in vec2 position;
layout(location = 1) in vec2 texCoord;
layout(location = 2) in vec4 tint;
layout(location = 3) in vec2 flags;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 color;
layout(location = 2) out vec2 style;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec4 frame;
};

void main()
{
    uv = texCoord;
    color = tint;
    style = flags;
    gl_Position = qt_Matrix * vec4(position, 0.0, 1.0);
}
