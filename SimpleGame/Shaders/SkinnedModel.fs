#version 330 core
in vec3 modelPoint;
in vec4 tint;
in vec3 glow;
in vec3 surfaceUv;
in vec2 screenPoint;
uniform vec4 playerReveal;
uniform sampler2D baseColorMap;
uniform bool linearOutput;
uniform float damageFlash;
out vec4 pixel;

void main()
{
    if (playerReveal.z > 0.0)
    {
        float radius = length((screenPoint - playerReveal.xy) / playerReveal.zw);
        float coverage = smoothstep(0.7, 1.0, radius);
        // The same screen-door pattern on every surface prevents stacked foliage
        // from becoming opaque again and preserves this model's depth testing.
        const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
        ivec2 cell = ivec2(gl_FragCoord.xy) % 4;
        if (coverage <= (float(bayer[cell.y * 4 + cell.x]) + 0.5) / 16.0) discard;
    }
    vec4 base = tint;
    if (surfaceUv.z > 0.5)
        base *= texture(baseColorMap, surfaceUv.xy);
    if (base.a < 0.01) discard;
    vec3 n = cross(dFdx(modelPoint), dFdy(modelPoint));
    n /= max(length(n), 0.00001);
    float light = 0.48 + 0.52 * abs(dot(n, normalize(vec3(0.3, 0.9, 0.3))));
    vec3 rgb = mix(base.rgb * light + glow, vec3(1.8, 1.2, 0.65), damageFlash);
    if (!linearOutput)
        rgb = mix(rgb * 12.92, 1.055 * pow(max(rgb, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055,
                  step(vec3(0.0031308), rgb));
    pixel = vec4(rgb, base.a);
}
