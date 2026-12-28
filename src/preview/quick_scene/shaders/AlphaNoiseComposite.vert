#version 440

layout(location = 0) in vec2 position;
layout(location = 1) in vec2 texCoord;
layout(location = 0) out vec2 uv;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec4 frame;
};

void main()
{
    uv = vec2(texCoord.x, 1.0 - texCoord.y);
    gl_Position = qt_Matrix * vec4(position, 0.0, 1.0);
}
