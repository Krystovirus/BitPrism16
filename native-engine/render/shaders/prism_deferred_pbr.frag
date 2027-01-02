#version 450

// Pass 4: Deferred PBR + Cascade 0 GI + Sprite PixelRamp Bevels & Contact Shadow
// + Z-Priority Canopy Occlusion + SNES Color Math Effect + Dual-Screen HUD Gate.

const float PI = 3.14159265359;

const uint FLAG_DUAL_SCREEN_ACTIVE     = 1u << 0; // Auto-hide top HUD when Companion display is active
const uint FLAG_ENABLE_PBR_NORMAL      = 1u << 1; // Disabled in "Pure" preset
const uint FLAG_ENABLE_RADIANCE_GI     = 1u << 2; // Toggle 2D Radiance Cascades GI
const uint FLAG_EFFECT_ADDITIVE        = 1u << 3; // SNES CGADSUB additive subscreen
const uint FLAG_ZELDA2_PIXELS          = 1u << 5;
const uint FLAG_EFFECT_SUBTRACTIVE     = 1u << 4; // SNES CGADSUB subtractive half-color shadow/window

layout(location = 0) in  vec2 vUV;
layout(location = 0) out vec4 outHdrColor;

layout(set = 0, binding = 0) uniform sampler2D uGAlbedo;
layout(set = 0, binding = 1) uniform sampler2D uGNormalRoughMetal;
layout(set = 0, binding = 2) uniform sampler2D uGEmissiveMaterial;
layout(set = 0, binding = 3) uniform sampler2D uCascade0;
layout(set = 0, binding = 4) uniform sampler2D uSpritesLayer;
layout(set = 0, binding = 5) uniform sampler2D uForegroundLayer; // CanopyHigh (BG1/BG2 prio=1)
layout(set = 0, binding = 6) uniform sampler2D uEffectLayer;     // ColorMathSubscreen
layout(set = 0, binding = 7) uniform sampler2D uHudLayer;        // HudOverlay

struct GpuPointLight {
    vec4 posRadiusIntensity; // xy = canvas px, z = radius px, w = intensity
    vec4 colorFlags;         // rgb = linear color, w > 0.5 = castShadows
};

layout(std430, set = 0, binding = 8) readonly buffer PointLightsBuffer {
    GpuPointLight lights[];
} uLights;

layout(push_constant) uniform DeferredPushConstants {
    vec2  canvasSize;       // offset 0
    uvec2 cascadeGridSize;  // offset 8
    uint  lightCount;       // offset 16
    uint  flags;            // offset 20
    float giStrength;       // offset 24
    float lightHeightZ;     // offset 28
    float spriteReliefStr;  // offset 32 (PixelRamp bevel normal intensity)
    float spriteShadowStr;  // offset 36 (Layer-Z drop shadow intensity)
} pc;

const vec2 kCascade0Dirs[4] = vec2[4](
    vec2( 0.70710678,  0.70710678),
    vec2(-0.70710678,  0.70710678),
    vec2(-0.70710678, -0.70710678),
    vec2( 0.70710678, -0.70710678)
);

float luminance(vec3 c) {
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

void fetchProbe(ivec2 probeCoord, uvec2 probeCount, out vec3 avgColor, out vec2 dirSum) {
    ivec2 clamped   = clamp(probeCoord, ivec2(0), ivec2(probeCount) - ivec2(1));
    ivec2 baseTexel = clamped * 2;

    avgColor = vec3(0.0);
    dirSum   = vec2(0.0);
    for (int i = 0; i < 4; ++i) {
        ivec2 offset = ivec2(i & 1, i >> 1);
        vec3 rayCol = texelFetch(uCascade0, baseTexel + offset, 0).rgb;
        avgColor += rayCol;
        dirSum   += kCascade0Dirs[i] * luminance(rayCol);
    }
    avgColor *= 0.25;
}

void sampleGlobalIllumination(vec2 uv, out vec3 giColor, out vec3 dominantLightDir, out float directionality) {
    if ((pc.flags & FLAG_ENABLE_RADIANCE_GI) == 0u || pc.cascadeGridSize.x < 2u || pc.cascadeGridSize.y < 2u) {
        giColor          = vec3(0.72, 0.76, 0.84);
        dominantLightDir = normalize(vec3(-0.35, -0.45, 0.82));
        directionality   = 0.35;
        return;
    }

    uvec2 probeCount = pc.cascadeGridSize / 2u;
    vec2  probePos   = uv * vec2(probeCount) - 0.5;
    ivec2 baseProbe  = ivec2(floor(probePos));
    vec2  w          = fract(probePos);

    vec3 c00, c10, c01, c11;
    vec2 d00, d10, d01, d11;
    fetchProbe(baseProbe + ivec2(0, 0), probeCount, c00, d00);
    fetchProbe(baseProbe + ivec2(1, 0), probeCount, c10, d10);
    fetchProbe(baseProbe + ivec2(0, 1), probeCount, c01, d01);
    fetchProbe(baseProbe + ivec2(1, 1), probeCount, c11, d11);

    giColor = mix(mix(c00, c10, w.x), mix(c01, c11, w.x), w.y) * pc.giStrength;
    vec2 blendedDir = mix(mix(d00, d10, w.x), mix(d01, d11, w.x), w.y);

    float dirLen    = length(blendedDir);
    float totalLuma = max(luminance(giColor), 0.0001);
    directionality  = clamp(dirLen / totalLuma, 0.0, 1.0);

    vec2 normXY = (dirLen > 0.0001) ? (blendedDir / dirLen) : vec2(-0.2, -0.3);
    dominantLightDir = normalize(vec3(normXY, 0.65));
}

vec3 evalPbrLight(vec3 albedo, vec3 N, float roughness, float metallic, vec3 L, vec3 radiance) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0001) return vec3(0.0);

    vec3  V     = vec3(0.0, 0.0, 1.0);
    vec3  H     = normalize(L + V);
    float NdotV = max(N.z, 0.001);
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 F  = F0 + (1.0 - F0) * pow(1.0 - HdotV, 5.0);

    float a  = max(roughness * roughness, 0.02);
    float a2 = a * a;
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    float D = a2 / (PI * denom * denom + 0.0001);

    float k = ((roughness + 1.0) * (roughness + 1.0)) * 0.125;
    float G = (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));

    vec3 specular = (D * G * F) / (4.0 * NdotV * NdotL + 0.001);
    vec3 kD       = (vec3(1.0) - F) * (1.0 - metallic);
    vec3 diffuse  = kD * albedo / PI;
    return (diffuse + specular) * radiance * NdotL;
}

// FIX #3: Procedural PixelRamp bevel normal for sprites (eliminates flat cardboard-cutout look!)
vec3 computeSpriteBevelNormal(vec2 uv) {
    vec2 t = 1.0 / max(pc.canvasSize, vec2(1.0));
    vec4 sL = texture(uSpritesLayer, uv + vec2(-t.x, 0.0));
    vec4 sR = texture(uSpritesLayer, uv + vec2( t.x, 0.0));
    vec4 sU = texture(uSpritesLayer, uv + vec2(0.0, -t.y));
    vec4 sD = texture(uSpritesLayer, uv + vec2(0.0,  t.y));

    float hL = sL.a * (0.45 + 0.55 * luminance(sL.rgb));
    float hR = sR.a * (0.45 + 0.55 * luminance(sR.rgb));
    float hU = sU.a * (0.45 + 0.55 * luminance(sU.rgb));
    float hD = sD.a * (0.45 + 0.55 * luminance(sD.rgb));

    return normalize(vec3((hL - hR) * pc.spriteReliefStr, (hU - hD) * pc.spriteReliefStr, 1.0));
}

void main() {
    vec4 gAlbedo = texture(uGAlbedo, vUV);
    vec4 gNrm    = texture(uGNormalRoughMetal, vUV);
    vec4 gEmis   = texture(uGEmissiveMaterial, vUV);

    vec3  albedo    = gAlbedo.rgb;
    float roughness = clamp(gNrm.z, 0.05, 1.0);
    float metallic  = clamp(gNrm.w, 0.0, 1.0);
    bool  pbrOn     = (pc.flags & FLAG_ENABLE_PBR_NORMAL) != 0u;
    bool handheldLayers = (pc.flags & 64u) != 0u;
    bool pixelArt = (pc.flags & FLAG_ZELDA2_PIXELS) != 0u;

    vec3 N = vec3(0.0, 0.0, 1.0);
    if (pbrOn) {
        vec2 nXY = gNrm.xy * 2.0 - 1.0;
        float nZ = sqrt(max(0.0, 1.0 - dot(nXY, nXY)));
        N = normalize(vec3(nXY, nZ));
    }

    vec3  giColor;
    vec3  giDir;
    float giDirectionality;
    sampleGlobalIllumination(vUV, giColor, giDir, giDirectionality);

    vec3 worldColor = pbrOn
        ? (albedo * giColor * (1.0 - 0.45 * giDirectionality) +
           evalPbrLight(albedo, N, roughness, metallic, giDir, giColor * (1.35 * giDirectionality)))
        : albedo;
    if (pixelArt && pbrOn) {
        // Keep authored dark masonry readable, preserving relief and a gentle
        // cool directional fill. The source colours are already display-space.
        float bevel = clamp(dot(N, normalize(vec3(-0.25,-0.42,0.87))),0.0,1.0);
        worldColor = albedo * (vec3(0.88,0.90,0.94) + vec3(0.12*bevel)
            + min(giColor,vec3(1.0))*0.035);
    }

    // Analytical PointLight2D (torches, player lantern, explosions)
    vec2 fragPx = vUV * pc.canvasSize;
    vec3 spriteExtraLight = vec3(0.0);
    vec3 primaryLightDir  = giDir;
    float strongestLight  = 0.0;
    uint safeCount = min(pc.lightCount, 32u);

    if (pbrOn) {
        for (uint i = 0u; i < safeCount; ++i) {
            vec4 p = uLights.lights[i].posRadiusIntensity;
            vec4 c = uLights.lights[i].colorFlags;

            vec2  delta2D = p.xy - fragPx;
            float dist2D  = length(delta2D);
            if (dist2D >= p.z) continue;

            float normDist = dist2D / max(p.z, 1.0);
            float atten    = pow(clamp(1.0 - normDist * normDist, 0.0, 1.0), 2.0);
            vec3  radiance = c.rgb * (p.w * atten);

            vec3 L = normalize(vec3(delta2D, pc.lightHeightZ));
            if (pixelArt)
                worldColor += albedo * radiance * (0.25 + 0.24 * max(dot(N,L),0.0));
            else
                worldColor += evalPbrLight(albedo, N, roughness, metallic, L, radiance);
            spriteExtraLight += radiance * 0.55;

            if (p.w * atten > strongestLight) {
                strongestLight  = p.w * atten;
                primaryLightDir = L;
            }
        }
        if (!pixelArt) worldColor += gEmis.rgb;
    }

    vec3 finalColor = worldColor;

    // FIX #3a: Layer-Z Sprite Contact Drop Shadow projected onto worldColor
    if (pbrOn && pc.spriteShadowStr > 0.01) {
        vec2 shadowUV = vUV - vec2(2.5, 3.5) / max(pc.canvasSize, vec2(1.0));
        float shadowAlpha = texture(uSpritesLayer, clamp(shadowUV, vec2(0.0), vec2(1.0))).a;
        finalColor *= (1.0 - shadowAlpha * pc.spriteShadowStr);
    }

    // FIX #3b: Sprites lit with procedural PixelRamp bevel normals
    vec4 spr = texture(uSpritesLayer, vUV);
    if (spr.a > 0.001) {
        if (pbrOn) {
            vec3 sprN = computeSpriteBevelNormal(vUV);
            vec3 baseLight = max(giColor * 0.85 + spriteExtraLight * 0.6, vec3(0.32));
            vec3 sprLit = spr.rgb * baseLight +
                          evalPbrLight(spr.rgb, sprN, 0.42, 0.12, primaryLightDir, giColor * 0.8 + spriteExtraLight);
            if (pixelArt) {
                // Colour and silhouette first. Tiny directional bevel + local
                // warm illumination, not the former double-lit sprite washout.
                float bevel = clamp(dot(sprN,primaryLightDir),0.0,1.0);
                sprLit = spr.rgb * (0.96 + bevel*0.08 + min(spriteExtraLight,vec3(0.38))*0.24);
                if (uint(round(gEmis.a*255.0)) == 7u) sprLit = spr.rgb;
            }
            if (handheldLayers) {
                float bevel = clamp(dot(sprN,primaryLightDir),0.0,1.0);
                sprLit = spr.rgb * (0.93 + bevel*0.13 + min(giColor,vec3(0.35))*0.15);
            }
            finalColor = mix(finalColor, sprLit, spr.a);
        } else {
            finalColor = mix(finalColor, spr.rgb, spr.a);
        }
    }

    // FIX #1a: Z-Priority CanopyHigh (SNES BG1/BG2 prio=1 trees & arches ABOVE player!)
    vec4 fg = texture(uForegroundLayer, vUV);
    if (fg.a > 0.001) {
        vec3 fgLight = pbrOn ? max(giColor + spriteExtraLight * 0.55, vec3(0.28)) : vec3(1.0);
        if (handheldLayers) fgLight = max(fgLight,vec3(0.94));
        finalColor = mix(finalColor, fg.rgb * fgLight, fg.a);
    }

    // FIX #1b: SNES Subscreen Color Math Effect layer (Alpha / Additive / SubtractiveHalf)
    vec4 fx = texture(uEffectLayer, vUV);
    if (fx.a > 0.001) {
        if ((pc.flags & FLAG_EFFECT_ADDITIVE) != 0u) {
            finalColor += fx.rgb * fx.a;
        } else if ((pc.flags & FLAG_EFFECT_SUBTRACTIVE) != 0u) {
            finalColor = max(finalColor - fx.rgb * (fx.a * 0.5), vec3(0.0));
        } else {
            finalColor = mix(finalColor, fx.rgb, fx.a);
        }
    }

    // Top HUD: unlit, automatically hidden when Dual-Screen Companion display is active
    if (handheldLayers || (!pixelArt && (pc.flags & FLAG_DUAL_SCREEN_ACTIVE) == 0u)) {
        vec4 hud = texture(uHudLayer, vUV);
        if (hud.a > 0.001) {
            finalColor = mix(finalColor, hud.rgb, hud.a);
        }
    }

    outHdrColor = vec4(finalColor, 1.0);
}
