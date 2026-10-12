#version 330 core

in vec2 texCoord;
in vec4 tint;
in vec2 localPoint;
flat in vec2 ellipseRadii;
flat in float shapeKind;
flat in float strokeWidth;
uniform sampler2D image;
uniform bool linearOutput;
uniform bool unifiedGeometry;
out vec4 pixel;

void main()
{
    pixel = tint * texture(image, texCoord);
    if (unifiedGeometry && shapeKind >= 2.0)
    {
        vec2 q = localPoint / ellipseRadii;
        float radius = length(q);
        float gradient = radius > 0.0001 ? length(q / ellipseRadii) / radius
                                        : 1.0 / min(ellipseRadii.x, ellipseRadii.y);
        float distanceToEdge = (radius - 1.0) / max(gradient, 0.0001);
        float distanceToShape = shapeKind > 2.5 ? abs(distanceToEdge) - strokeWidth * 0.5 : distanceToEdge;
        float antialias = max(fwidth(distanceToShape) * 0.5, 0.0001);
        pixel.a *= 1.0 - smoothstep(-antialias, antialias, distanceToShape);
        if (pixel.a <= 0.0) discard;
    }
    if (linearOutput)
    {
        pixel.rgb = mix(pixel.rgb / 12.92,
                        pow(max((pixel.rgb + 0.055) / 1.055, vec3(0.0)), vec3(2.4)),
                        step(vec3(0.04045), pixel.rgb));
    }
}
