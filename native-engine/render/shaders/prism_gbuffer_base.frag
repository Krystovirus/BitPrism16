#version 450

const uint MAT_DEFAULT          = 0u;
const uint MAT_WATER_REFLECTIVE = 1u;
const uint MAT_LAVA_EMISSIVE    = 2u;
const uint MAT_SOLID_OCCLUDER   = 3u;
const uint MAT_FOLIAGE_WIND     = 4u;
const uint MAT_ICE_REFLECTIVE   = 5u;
const uint MAT_METALLIC         = 6u;
const uint MAT_EMISSIVE_LIGHT   = 7u;

layout(location = 0) in vec2 vUV;

layout(location = 0) out vec4 outAlbedo;           // RT0 (RGBA8_UNORM / SRGB)
layout(location = 1) out vec4 outNormalRoughMetal; // RT1 (RG=Normal.xy, B=Rough, A=Metal)
layout(location = 2) out vec4 outEmissiveMaterial; // RT2 (RGB=Emissive, A=MaterialTag/255)

layout(set = 0, binding = 0) uniform sampler2D uBackdropFar;  // Far parallax / behind-BG NES sprites
layout(set = 0, binding = 1) uniform sampler2D uBaseLayer;    // WorldLow (BG1/BG2 prio=0)
layout(set = 0, binding = 2) uniform sampler2D uMaterialMask; // R8_UNORM (MaterialTag/255)

layout(push_constant) uniform BaseGBufferPushConstants {
    vec2  texelSize;           // 1.0 / canvasSize
    float autoNormalStrength;  // e.g. 2.2
    float emissiveBoost;       // e.g. 1.8
} pc;

vec3 sampleWorldColor(vec2 uv) {
    vec4 farCol = texture(uBackdropFar, uv);
    vec4 lowCol = texture(uBaseLayer, uv);
    return mix(farCol.rgb, lowCol.rgb, lowCol.a);
}

float sampleHeight(vec2 uv) {
    vec3 c = sampleWorldColor(uv);
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

// Fast 3x3 Sobel normal estimator turning retro pixel stonework into volumetric normals
vec2 computeAutoNormalXY(vec2 uv) {
    vec2 t = pc.texelSize;
    float tl = sampleHeight(uv + vec2(-t.x, -t.y));
    float tc = sampleHeight(uv + vec2( 0.0, -t.y));
    float tr = sampleHeight(uv + vec2( t.x, -t.y));
    float ml = sampleHeight(uv + vec2(-t.x,  0.0));
    float mr = sampleHeight(uv + vec2( t.x,  0.0));
    float bl = sampleHeight(uv + vec2(-t.x,  t.y));
    float bc = sampleHeight(uv + vec2( 0.0,  t.y));
    float br = sampleHeight(uv + vec2( t.x,  t.y));

    float dx = (tr + 2.0 * mr + br) - (tl + 2.0 * ml + bl);
    float dy = (bl + 2.0 * bc + br) - (tl + 2.0 * tc + tr);

    vec3 n = normalize(vec3(-dx * pc.autoNormalStrength, -dy * pc.autoNormalStrength, 1.0));
    return n.xy;
}

void main() {
    vec3 baseColor = sampleWorldColor(vUV);
    uint tag       = uint(round(texture(uMaterialMask, vUV).r * 255.0));
    // Native Zelda II supplies display-space authored pixel art. Heuristic red
    // carpet or blue drapery is not lava/water; real fire is stamped as tag 7.
    bool pixelArt = pc.emissiveBoost < 0.0;
    if (pixelArt && tag != MAT_EMISSIVE_LIGHT) tag = MAT_DEFAULT;

    vec2 normalXY = (tag == MAT_WATER_REFLECTIVE || tag == MAT_ICE_REFLECTIVE)
        ? vec2(0.0)
        : computeAutoNormalXY(vUV);

    float roughness = 0.76;
    float metallic  = 0.0;
    vec3  emissive  = vec3(0.0);

    if (tag == MAT_METALLIC) {
        roughness = 0.26;
        metallic  = 0.85;
    } else if (tag == MAT_SOLID_OCCLUDER) {
        roughness = 0.84;
    } else if (tag == MAT_LAVA_EMISSIVE || tag == MAT_EMISSIVE_LIGHT) {
        roughness = 0.42;
        emissive  = pixelArt ? vec3(0.0) : baseColor * pc.emissiveBoost;
    }

    outAlbedo           = vec4(baseColor, 1.0);
    outNormalRoughMetal = vec4(normalXY * 0.5 + 0.5, roughness, metallic);
    outEmissiveMaterial = vec4(emissive, float(tag) / 255.0);
}
