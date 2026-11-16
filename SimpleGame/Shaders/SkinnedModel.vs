#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 color;
layout(location = 2) in vec3 emission;
layout(location = 3) in vec4 weights;
layout(location = 4) in uvec4 joints;
layout(location = 5) in vec3 textureUv;
uniform samplerBuffer bones;
uniform vec2 feet;
uniform float modelScale;
uniform float yaw;
out vec3 modelPoint;
out vec4 tint;
out vec3 glow;
out vec3 surfaceUv;
out vec2 screenPoint;

mat4 bone(uint index)
{
    int p = int(index) * 4;
    return mat4(texelFetch(bones, p), texelFetch(bones, p + 1),
                texelFetch(bones, p + 2), texelFetch(bones, p + 3));
}

void main()
{
    mat4 skin = bone(joints.x) * weights.x + bone(joints.y) * weights.y
              + bone(joints.z) * weights.z + bone(joints.w) * weights.w;
    vec3 p = (skin * vec4(position, 1.0)).xyz;
    float c = cos(yaw), s = sin(yaw);
    p = vec3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z) * modelScale;
    vec2 pixel = feet + vec2((p.x + p.z) * 16.0, (p.x - p.z) * 8.0 - p.y * 32.0);
    gl_Position = vec4(pixel.x / 640.0 - 1.0, 1.0 - pixel.y / 400.0,
                       -clamp(dot(p, vec3(2.0, 1.0, -2.0)) / 512.0, -0.99, 0.99), 1.0);
    modelPoint = p;
    tint = color;
    glow = emission;
    surfaceUv = textureUv;
    screenPoint = pixel;
}
