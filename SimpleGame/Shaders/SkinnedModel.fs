#version 330 core
in vec3 modelPoint;
in vec4 tint;
in vec3 glow;
uniform bool linearOutput;
uniform float damageFlash;
out vec4 pixel;

void main()
{
    if (tint.a < 0.01) discard;
    vec3 n = cross(dFdx(modelPoint), dFdy(modelPoint));
    n /= max(length(n), 0.00001);
    float light = 0.48 + 0.52 * abs(dot(n, normalize(vec3(0.3, 0.9, 0.3))));
    vec3 rgb = mix(tint.rgb * light + glow, vec3(1.8, 1.2, 0.65), damageFlash);
    if (!linearOutput)
        rgb = mix(rgb * 12.92, 1.055 * pow(max(rgb, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055,
                  step(vec3(0.0031308), rgb));
    pixel = vec4(rgb, tint.a);
}
