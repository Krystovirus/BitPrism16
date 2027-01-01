#version 450
// A procedural, contiguous 96x64 grid, instanced once per composed GB/GBC/GBA frame.
// Luminance estimates relief, NOT emulated PPU depth. Border vertices stay fixed.
layout(location=0) out vec2 vUV;
layout(set=0,binding=2) uniform sampler2D uNativePixels;
layout(push_constant) uniform TonemapPC {
    float exposure; float bloom; float saturation; uint presetMode;
    float uvScaleX; float uvScaleY;
} pc;
const ivec2 cells=ivec2(96,64);
const ivec2 corner[6]=ivec2[6](ivec2(0,0),ivec2(1,0),ivec2(0,1),ivec2(0,1),ivec2(1,0),ivec2(1,1));
float luma(ivec2 p,ivec2 limit) {
    return dot(texelFetch(uNativePixels,clamp(p,ivec2(0),limit),0).rgb,vec3(.2126,.7152,.0722));
}
void main() {
    int cell=gl_VertexIndex/6;
    vUV=vec2(ivec2(cell%cells.x,cell/cells.x)+corner[gl_VertexIndex%6])/vec2(cells);
    ivec2 limit=ivec2(round(vec2(textureSize(uNativePixels,0))*vec2(pc.uvScaleX,pc.uvScaleY)))-1;
    ivec2 p=ivec2(round(vUV*vec2(limit)));
    float height=(2.0*luma(p,limit)+luma(p-ivec2(1),limit)+luma(p+ivec2(1),limit))*.25;
    vec2 edge=min(vUV,1.0-vUV);
    float z=.038*smoothstep(.04,.94,height)*smoothstep(0.0,.07,min(edge.x,edge.y));
    // Oblique projection plus a mild perspective foreshortening. Maximum displacement
    // stays below the grid pitch; tiles remain a continuous surface, no depth sorting.
    float w=1.0-.12*z;
    gl_Position=vec4((2.0*vUV-1.0)+vec2(.13,-.17)*z,(.5-z)*w,w);
}
