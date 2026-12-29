#version 450

// Feedback-loop-free Water/Ice Pass (Pass 2):
// Reads Pass 1 G-Buffer (uBaseAlbedo, uBaseNormalRoughMetal, uEmissiveMaterial) and writes
// cleanly into Pass 2 ping-pong G-Buffer outputs without Vulkan read-write hazards.

const uint MAT_WATER_REFLECTIVE = 1u;
const uint MAT_ICE_REFLECTIVE   = 5u;

layout(location = 0) in vec2 vUV;

layout(location = 0) out vec4 outAlbedo;
layout(location = 1) out vec4 outNormalRoughMetal;

layout(set = 0, binding = 0) uniform sampler2D uBaseAlbedo;
layout(set = 0, binding = 1) uniform sampler2D uBaseNormalRoughMetal;
layout(set = 0, binding = 2) uniform sampler2D uEmissiveMaterial;
layout(set = 0, binding = 3) uniform sampler2D uSpritesBuffer;
layout(set = 0, binding = 4) uniform sampler2D uWaterNormalMap;

layout(push_constant) uniform WaterPushConstants {
    vec2  scrollOffset;        // layer.scrollX / scrollY in game px
    vec2  canvasSize;          // e.g. vec2(426.0, 240.0)
    float time;                // seconds
    float tileWorldScale;      // e.g. 64.0
    float waveStrength;        // e.g. 0.022
    float causticStrength;     // e.g. 0.34
    uint  enableWaterSsr;      // 1 = enabled, 0 = bypass
    uint  useProceduralNormal; // 1 = analytic waves (zero external pack needed)
} pc;

vec3 sampleProceduralWaterNormal(vec2 worldUV, float t) {
    vec2 p1 = worldUV * 4.2 + vec2(t * 1.15, t * 0.65);
    vec2 p2 = worldUV * 6.7 + vec2(-t * 0.90, t * 1.25);
    float nx = cos(p1.x + sin(p1.y)) * 0.38 + sin(p2.x - p2.y) * 0.24;
    float ny = sin(p1.y - cos(p1.x)) * 0.38 + cos(p2.y + p2.x) * 0.24;
    return normalize(vec3(nx, ny, 1.0));
}

vec3 sampleWaterNormal(vec2 worldUV, float t) {
    if (pc.useProceduralNormal != 0u) {
        return sampleProceduralWaterNormal(worldUV, t);
    }
    vec2 uvA = worldUV + vec2( t * 0.045,  t * 0.025);
    vec2 uvB = worldUV * 1.37 + vec2(-t * 0.032,  t * 0.040);
    vec3 nA = texture(uWaterNormalMap, uvA).xyz * 2.0 - 1.0;
    vec3 nB = texture(uWaterNormalMap, uvB).xyz * 2.0 - 1.0;
    return normalize(vec3(nA.xy + nB.xy, max(nA.z * nB.z, 0.1)));
}

float computeCaustics(vec2 worldUV, vec2 rippleOffset, float t) {
    vec2 p1 = (worldUV + rippleOffset * 1.5) * 3.1 + vec2(t * 0.18, -t * 0.12);
    vec2 p2 = (worldUV - rippleOffset * 1.2) * 2.7 + vec2(-t * 0.14, t * 0.21);
    float w1 = sin(p1.x * 6.2831 + cos(p1.y * 6.2831));
    float w2 = sin(p2.y * 6.2831 + cos(p2.x * 6.2831));
    float c  = clamp(1.0 - abs(w1 + w2) * 0.5, 0.0, 1.0);
    return pow(c, 5.0);
}

vec4 sampleSpriteReflection(vec2 uv, vec2 distortion) {
    vec4 refl = vec4(0.0);
    const int   kSteps   = 7;
    const float kMaxDist = 0.15;
    for (int i = 1; i <= kSteps; ++i) {
        float t = float(i) / float(kSteps);
        vec2 sampleUV = uv + vec2(distortion.x, -t * kMaxDist + distortion.y * 0.5);
        if (sampleUV.y < 0.0 || sampleUV.y > 1.0) break;
        vec4 spr = texture(uSpritesBuffer, sampleUV);
        if (spr.a > 0.15) {
            float fade = (1.0 - t * 0.72) * spr.a;
            refl = vec4(spr.rgb, fade);
            break;
        }
    }
    return refl;
}

void main() {
    vec4 baseAlbedo = texture(uBaseAlbedo, vUV);
    vec4 baseNrm    = texture(uBaseNormalRoughMetal, vUV);

    uint tag = uint(round(texture(uEmissiveMaterial, vUV).a * 255.0));
    if (pc.enableWaterSsr == 0u || (tag != MAT_WATER_REFLECTIVE && tag != MAT_ICE_REFLECTIVE)) {
        outAlbedo           = baseAlbedo;
        outNormalRoughMetal = baseNrm;
        return;
    }

    bool isIce = (tag == MAT_ICE_REFLECTIVE);
    vec2 worldPx = vUV * pc.canvasSize + pc.scrollOffset;
    vec2 worldUV = worldPx / max(pc.tileWorldScale, 1.0);

    vec3 waveNormal = isIce
        ? normalize(vec3(sampleWaterNormal(worldUV * 0.5, 0.0).xy * 0.15, 1.0))
        : sampleWaterNormal(worldUV, pc.time);

    vec2 distortion  = waveNormal.xy * (isIce ? pc.waveStrength * 0.15 : pc.waveStrength);
    vec2 refractedUV = clamp(vUV + distortion * 0.45, vec2(0.0), vec2(1.0));
    vec4 refrWater   = texture(uBaseAlbedo, refractedUV);

    float caustics   = isIce ? 0.0 : computeCaustics(worldUV, waveNormal.xy * 0.08, pc.time);
    vec3 waterColor  = refrWater.rgb + vec3(0.42, 0.84, 1.0) * (caustics * pc.causticStrength);

    vec4 spriteRefl  = sampleSpriteReflection(vUV, distortion);
    float reflFactor = (isIce ? 0.58 : 0.46) * spriteRefl.a;
    vec3 finalAlbedo = mix(waterColor, spriteRefl.rgb, reflFactor);

    float fresnel = clamp(1.0 - waveNormal.z, 0.0, 1.0);
    finalAlbedo  += vec3(0.10, 0.22, 0.30) * fresnel * (isIce ? 0.60 : 0.35);

    outAlbedo           = vec4(finalAlbedo, 1.0);
    outNormalRoughMetal = vec4(waveNormal.xy * 0.5 + 0.5, isIce ? 0.08 : 0.14, isIce ? 0.20 : 0.05);
}
