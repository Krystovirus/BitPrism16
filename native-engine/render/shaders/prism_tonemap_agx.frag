#version 450

const uint PRESET_PURE           = 0u;
const uint PRESET_PRISM_BALANCED = 1u;
const uint PRESET_PRISM_ULTRA    = 2u;

layout(location = 0) in  vec2 vUV;
layout(location = 0) out vec4 outSwapchainColor;

layout(set = 0, binding = 0) uniform sampler2D uHdrScene;
layout(set = 0, binding = 1) uniform sampler2D uBloomTex;
layout(set = 0, binding = 3) uniform sampler2D uPixelHud;

layout(push_constant) uniform TonemapPushConstants {
    float exposure;
    float bloomIntensity;
    float saturation;
    uint  presetMode;
    float uvScaleX;
    float uvScaleY;
    uint pixelFlags;
} pc;

// AgX matrices (Troy Sobotka / Filament column-major)
const mat3 kAgxInset = mat3(
    vec3(0.842479062253094,  0.0423282422610123, 0.0423756549057051),
    vec3(0.0784335999999992, 0.878468636469772,  0.0784336         ),
    vec3(0.0792237451477643, 0.0791661274605434, 0.879142973793104 )
);

const mat3 kAgxOutset = mat3(
    vec3( 1.19687900512017,   -0.0528968517574562, -0.0529716355144438),
    vec3(-0.0980208811401368,  1.15190312990417,   -0.0980434501171241),
    vec3(-0.0990297440797205, -0.0989611768448433,  1.15107367264116  )
);

vec3 agxDefaultContrastApprox(vec3 x) {
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return + 15.5     * x4 * x2
           - 40.14    * x4 * x
           + 31.96    * x4
           - 6.868    * x2 * x
           + 0.4298   * x2
           + 0.1191   * x
           - 0.00232;
}

vec3 agxLook(vec3 val, float contrastPower, float sat) {
    const vec3 lw = vec3(0.2126, 0.7152, 0.0722);
    float luma = dot(val, lw);
    val = pow(max(val, vec3(0.0)), vec3(contrastPower));
    return max(vec3(luma) + sat * (val - vec3(luma)), vec3(0.0));
}

vec3 tonemapAgxDisplay(vec3 linearColor, float contrastPower, float sat) {
    const float kMinEv = -12.47393;
    const float kMaxEv =  4.026069;

    vec3 val = kAgxInset * max(linearColor, vec3(0.0));
    val = clamp(log2(max(val, vec3(1e-6))), kMinEv, kMaxEv);
    val = (val - kMinEv) / (kMaxEv - kMinEv);
    val = agxDefaultContrastApprox(val);
    val = agxLook(val, contrastPower, sat);
    val = kAgxOutset * val;
    return clamp(val, 0.0, 1.0);
}

void main() {
    vec2 sampleUv = clamp(vUV * vec2(pc.uvScaleX, pc.uvScaleY), vec2(0.0), vec2(0.9995));
    vec3 hdr = texture(uHdrScene, sampleUv).rgb * pc.exposure;
    if ((pc.pixelFlags & 1u) != 0u) {
        // Point sampling at native texel centres, not the old bilinear scaling.
        // A soft shoulder only above 0.80 preserves dark/mid pixel-art colours.
        ivec2 extent=textureSize(uHdrScene,0);
        ivec2 activeExtent=max(ivec2(1),ivec2(round(vec2(extent)*vec2(pc.uvScaleX,pc.uvScaleY))));
        ivec2 px=clamp(ivec2(floor(vUV*vec2(activeExtent))),ivec2(0),activeExtent-1);
        vec3 col=max(texelFetch(uHdrScene,px,0).rgb,vec3(0.0));
        col += texture(uBloomTex,sampleUv).rgb*pc.bloomIntensity;
        col = min(col,vec3(0.80)) + 0.20*(vec3(1.0)-exp(-max(col-0.80,vec3(0.0))*5.0));
        if ((pc.pixelFlags & 2u) == 0u) {
            vec4 hud=texelFetch(uPixelHud,px,0);
            col=mix(col,hud.rgb,hud.a);
        }
        outSwapchainColor=vec4(clamp(col,0.0,1.0),1.0);
        return;
    }


    if (pc.presetMode == PRESET_PURE) {
        outSwapchainColor = vec4(clamp(hdr, 0.0, 1.0), 1.0);
        return;
    }

    vec3 bloom = texture(uBloomTex, sampleUv).rgb;
    hdr += bloom * pc.bloomIntensity;

    float contrast = (pc.presetMode == PRESET_PRISM_ULTRA) ? 1.18 : 1.06;
    vec3 displayColor = tonemapAgxDisplay(hdr, contrast, pc.saturation);

    float dither = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    displayColor = clamp(displayColor + dither / 255.0, 0.0, 1.0);

    outSwapchainColor = vec4(displayColor, 1.0);
}
