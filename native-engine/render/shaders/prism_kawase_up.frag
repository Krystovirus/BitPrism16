#version 450

layout(location = 0) in  vec2 vUV;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D uSrcTex;

layout(push_constant) uniform KawaseUpPushConstants {
    vec2  srcTexelSize;
    float offset;
    float _pad0;
} pc;

void main() {
    vec2 hp = pc.srcTexelSize * (0.5 * pc.offset);

    vec3 sum = vec3(0.0);
    sum += texture(uSrcTex, vUV + vec2(-hp.x * 2.0,  0.0)).rgb;
    sum += texture(uSrcTex, vUV + vec2(-hp.x,        hp.y)).rgb * 2.0;
    sum += texture(uSrcTex, vUV + vec2( 0.0,         hp.y * 2.0)).rgb;
    sum += texture(uSrcTex, vUV + vec2( hp.x,        hp.y)).rgb * 2.0;
    sum += texture(uSrcTex, vUV + vec2( hp.x * 2.0,  0.0)).rgb;
    sum += texture(uSrcTex, vUV + vec2( hp.x,       -hp.y)).rgb * 2.0;
    sum += texture(uSrcTex, vUV + vec2( 0.0,        -hp.y * 2.0)).rgb;
    sum += texture(uSrcTex, vUV + vec2(-hp.x,       -hp.y)).rgb * 2.0;

    outColor = vec4(sum / 12.0, 1.0);
}
