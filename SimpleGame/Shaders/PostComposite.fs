#version 330 core

in vec2 uv;
out vec4 pixel;
uniform sampler2D sceneImage;
uniform sampler2D softImage;
uniform sampler2D bloomImage;
uniform float exposure;
uniform float bloomStrength;
uniform float vignetteStrength;
uniform float edgeBlurStrength;

vec3 encodeSRGB(vec3 c)
{
    return mix(12.92 * c,
               1.055 * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055,
               step(vec3(0.0031308), c));
}

void main()
{
    float radius = length((uv - 0.5) * 2.0);
    float edge = smoothstep(0.42, 1.18, radius);
    vec3 color = mix(texture(sceneImage, uv).rgb,
                     texture(softImage, uv).rgb,
                     edge * clamp(edgeBlurStrength, 0.0, 1.0));
    color += texture(bloomImage, uv).rgb * max(bloomStrength, 0.0);
    float shade = 1.0 - clamp(vignetteStrength, 0.0, 0.95) * smoothstep(0.30, 1.35, radius);
    color *= shade;
    color = vec3(1.0) - exp(-max(color, vec3(0.0)) * max(exposure, 0.01));
    pixel = vec4(encodeSRGB(color), 1.0);
}
