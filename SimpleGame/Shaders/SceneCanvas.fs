#version 330 core

in vec2 texCoord;
in vec4 tint;
uniform sampler2D image;
uniform bool linearOutput;
out vec4 pixel;

void main()
{
    pixel = tint * texture(image, texCoord);
    if (linearOutput)
    {
        pixel.rgb = mix(pixel.rgb / 12.92,
                        pow(max((pixel.rgb + 0.055) / 1.055, vec3(0.0)), vec3(2.4)),
                        step(vec3(0.04045), pixel.rgb));
    }
}
