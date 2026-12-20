#version 330

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 aTexCoord;

uniform mat4 gFinalMatrix;
uniform float gMinHeight;
uniform float gMaxHeight;

uniform sampler2D gChanges;
uniform float gScale;
uniform float gStride;
uniform bool gRelief;
out float Debris;

vec2 sampleChange(vec2 index)
{
    vec2 uv = (index + 0.5) / (gStride * vec2(textureSize(gChanges, 0)));
    return textureLod(gChanges, uv, 0.0).rg;
}

out vec2 texCoord;
out vec3 WorldPos;
out vec3 WorldNormal;
out float HeightRatio;

void main()
{
    WorldPos = position;
    WorldNormal = normalize(normal);
    Debris = 0.0;
    if (gRelief)
    {
        vec2 ij = position.xz * gScale;
        vec2 change = sampleChange(ij);
        WorldPos.y += change.r;
        Debris = change.g;
        vec2 a = vec2(gStride, 0.0);
        float dx = sampleChange(ij + a.xy).r - sampleChange(ij - a.xy).r;
        float dz = sampleChange(ij + a.yx).r - sampleChange(ij - a.yx).r;
        WorldNormal = normalize(normal - vec3(dx, 0.0, dz) * (normal.y * gScale / (2.0 * gStride)));
    }
    gl_Position = gFinalMatrix * vec4(WorldPos, 1.0);
    float deltaHeight = max(gMaxHeight - gMinHeight, 0.0001);
    HeightRatio = clamp((WorldPos.y - gMinHeight) / deltaHeight, 0.0, 1.0);
    texCoord = aTexCoord;
}
