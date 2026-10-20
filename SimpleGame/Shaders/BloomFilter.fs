#version 330 core

in vec2 uv;
out vec4 pixel;
uniform sampler2D source;
uniform int mode;
uniform vec2 direction;
uniform float threshold;
uniform float knee;

void main()
{
    vec2 texel = 1.0 / vec2(textureSize(source, 0));
    if (mode == 0)
    {
        // Threshold before downsampling, preserving tiny embers.
        vec3 sum = vec3(0.0);
        for (int y = 0; y < 2; ++y)
        {
            for (int x = 0; x < 2; ++x)
            {
                vec3 c = texture(source, uv + (vec2(x, y) - 0.5) * texel).rgb;
                float peak = max(c.r, max(c.g, c.b));
                float k = max(knee, 0.0001);
                float soft = clamp(peak - threshold + k, 0.0, 2.0 * k);
                soft = soft * soft / (4.0 * k);
                float contribution = max(peak - threshold, soft) / max(peak, 0.0001);
                sum += c * contribution;
            }
        }
        pixel = vec4(sum * 0.25, 1.0);
    }
    else if (mode == 2)
    {
        // Wide bloom: low-resolution average, preserving energy across scales.
        vec3 sum = vec3(0.0);
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x)
                sum += texture(source, uv + (vec2(x, y) - 1.5) * texel).rgb;
        pixel = vec4(sum * 0.0625, 1.0);
    }
    else
    {
        vec2 stepUV = direction * texel;
        vec3 c = texture(source, uv).rgb * 0.2270270270;
        c += texture(source, uv + stepUV * 1.3846153846).rgb * 0.3162162162;
        c += texture(source, uv - stepUV * 1.3846153846).rgb * 0.3162162162;
        c += texture(source, uv + stepUV * 3.2307692308).rgb * 0.0702702703;
        c += texture(source, uv - stepUV * 3.2307692308).rgb * 0.0702702703;
        pixel = vec4(c, 1.0);
    }
}
