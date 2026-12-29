#version 450

struct GpuPbrTileDraw {
    vec4 screenRect;      // xy = screenX, screenY (px); zw = width, height (px)
    vec4 atlasInfo;       // x = cellX, y = cellY, z = pageIndex, w = flipFlags (bit0=H, bit1=V)
    vec4 materialParams;  // x = materialTag, y = normalScale, z = emissiveBoost, w = flags
};

layout(std430, set = 0, binding = 0) readonly buffer PbrTileInstances {
    GpuPbrTileDraw instances[];
} uTiles;

layout(push_constant) uniform PbrTilePushConstants {
    vec2  canvasSize;
    vec2  atlasSize;
    float tileSizePx;
    float paddingPx;
} pc;

layout(location = 0) out vec2      vAtlasUV;
layout(location = 1) flat out uint vPageIndex;
layout(location = 2) flat out vec2 vFlipNormalSign;
layout(location = 3) flat out vec4 vMaterialParams;

const vec2 kQuadCorners[4] = vec2[4](
    vec2(0.0, 0.0),
    vec2(1.0, 0.0),
    vec2(0.0, 1.0),
    vec2(1.0, 1.0)
);

void main() {
    GpuPbrTileDraw inst = uTiles.instances[gl_InstanceIndex];
    vec2 corner = kQuadCorners[gl_VertexIndex];

    vec2 pxPos = inst.screenRect.xy + corner * inst.screenRect.zw;
    vec2 ndc   = (pxPos / pc.canvasSize) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);

    uint flipFlags = uint(inst.atlasInfo.w + 0.5);
    bool flipH = (flipFlags & 1u) != 0u;
    bool flipV = (flipFlags & 2u) != 0u;

    vec2 localUV = vec2(
        flipH ? (1.0 - corner.x) : corner.x,
        flipV ? (1.0 - corner.y) : corner.y
    );

    float cellStride = pc.tileSizePx + pc.paddingPx * 2.0;
    vec2  cellOrigin = inst.atlasInfo.xy * cellStride + vec2(pc.paddingPx);
    vAtlasUV         = (cellOrigin + localUV * pc.tileSizePx) / pc.atlasSize;

    vPageIndex      = uint(inst.atlasInfo.z + 0.5);
    vFlipNormalSign = vec2(flipH ? -1.0 : 1.0, flipV ? -1.0 : 1.0);
    vMaterialParams = inst.materialParams;
}
