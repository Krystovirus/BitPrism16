#version 450

layout(location = 0) in  vec2 vUV;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D uSrcTex;

layout(push_constant) uniform KawaseDownPushConstants {
    vec2  srcTexelSize;
    float offset;
    float threshold;
    float softKnee;
    uint  isFirstPass;
} pc;

vec3 prefilterBloom(vec3 col) {
    col = min(col, vec3(12.0));
    float brightness = max(col.r, max(col.g, col.b));
    float knee = pc.threshold * pc.softKnee + 0.0001;
    float soft = clamp(brightness - pc.threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee);
    float contrib = max(soft, brightness - pc.threshold) / max(brightness, 0.0001);
    return col * contrib;
}

void main() {
    vec2 halfPixel = pc.srcTexelSize * (0.5 * pc.offset);

    vec3 sum = texture(uSrcTex, vUV).rgb * 4.0;
    sum += texture(uSrcTex, vUV + vec2(-halfPixel.x, -halfPixel.y)).rgb;
    sum += texture(uSrcTex, vUV + vec2( halfPixel.x, -halfPixel.y)).rgb;
    sum += texture(uSrcTex, vUV + vec2(-halfPixel.x,  halfPixel.y)).rgb;
    sum += texture(uSrcTex, vUV + vec2( halfPixel.x,  halfPixel.y)).rgb;

    vec3 result = sum * 0.125;
    if (pc.isFirstPass != 0u) {
        result = prefilterBloom(result);
    }
    outColor = vec4(result, 1.0);
}
