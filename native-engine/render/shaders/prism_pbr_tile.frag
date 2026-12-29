#version 450

layout(location = 0) in vec2      vAtlasUV;
layout(location = 1) flat in uint vPageIndex;
layout(location = 2) flat in vec2 vFlipNormalSign;
layout(location = 3) flat in vec4 vMaterialParams;

layout(location = 0) out vec4 outAlbedo;
layout(location = 1) out vec4 outNormalRoughMetal;
layout(location = 2) out vec4 outEmissiveMaterial;

layout(set = 0, binding = 1) uniform sampler2DArray uAtlasAlbedo;
layout(set = 0, binding = 2) uniform sampler2DArray uAtlasNrm;
layout(set = 0, binding = 3) uniform sampler2DArray uAtlasEmissive;

void main() {
    vec3 uvw = vec3(vAtlasUV, float(vPageIndex));
    vec4 alb = texture(uAtlasAlbedo, uvw);
    if (alb.a < 0.05) {
        discard;
    }

    vec4 nrm = texture(uAtlasNrm, uvw);
    float tag           = vMaterialParams.x;
    float normalScale   = vMaterialParams.y;
    float emissiveBoost = vMaterialParams.z;
    uint  tileFlags     = uint(vMaterialParams.w + 0.5);

    vec2 nXY = (nrm.rg * 2.0 - 1.0) * vFlipNormalSign * normalScale;
    float lenSq = dot(nXY, nXY);
    if (lenSq > 0.99) {
        nXY *= inversesqrt(lenSq) * 0.995;
    }

    vec3 emissive = vec3(0.0);
    if ((tileFlags & 1u) != 0u) {
        emissive = texture(uAtlasEmissive, uvw).rgb * emissiveBoost;
    }

    outAlbedo           = vec4(alb.rgb, 1.0);
    outNormalRoughMetal = vec4(nXY * 0.5 + 0.5, nrm.b, nrm.a);
    outEmissiveMaterial = vec4(emissive, tag / 255.0);
}
