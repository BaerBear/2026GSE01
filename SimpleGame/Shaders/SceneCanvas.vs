#version 330 core

layout(location = 0) in vec3 meshPoint;
layout(location = 1) in vec2 corner0;
layout(location = 2) in vec2 corner1;
layout(location = 3) in vec2 corner2;
layout(location = 4) in vec2 corner3;
layout(location = 5) in vec4 color;
layout(location = 6) in float stroke;
layout(location = 7) in float shape;
uniform bool unifiedGeometry;

out vec2 texCoord;
out vec2 screenPoint;
out vec4 tint;
out vec2 localPoint;
flat out vec2 ellipseRadii;
flat out float shapeKind;
flat out float strokeWidth;

void main()
{
    vec2 point =
        mix(mix(corner0, corner1, meshPoint.x), mix(corner3, corner2, meshPoint.x), meshPoint.y);
    ellipseRadii = max(abs(corner2 - corner0) * 0.5, vec2(0.0001));
    localPoint = vec2(0.0);
    shapeKind = shape;
    strokeWidth = stroke;
    if (unifiedGeometry && shape >= 2.0)
    {
        // Disc and ring share the cached unit quad; the fragment shader supplies coverage.
        float padding = (shape > 2.5 ? stroke * 0.5 : 0.0) + 1.0;
        localPoint = (meshPoint.xy * 2.0 - 1.0) * (ellipseRadii + padding);
        point = (corner0 + corner2) * 0.5 + localPoint;
    }
    else if (meshPoint.z != 0.0)
    {
        // Ring meshes keep their screen-space stroke width as the ellipse is scaled.
        vec2 extent = max(abs(corner2 - corner0), vec2(0.0001));
        vec2 normal = normalize((meshPoint.xy - 0.5) / extent);
        point += normal * meshPoint.z * stroke * 0.5;
    }
    gl_Position = vec4(point.x / 640.0 - 1.0, 1.0 - point.y / 400.0, 0.0, 1.0);
    texCoord = meshPoint.xy;
    screenPoint = point;
    tint = color;
}
