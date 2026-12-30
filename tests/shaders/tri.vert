#version 450
// SPDX-License-Identifier: MIT
layout(push_constant) uniform P{float z;float r;float s;}; layout(location=0) flat out float c;
void main(){vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2); gl_Position=vec4((p*2-1)*vec2(s,1),z,1); c=r;}
