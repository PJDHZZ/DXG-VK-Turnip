#version 450
// SPDX-License-Identifier: MIT
layout(location=0) flat in float c; layout(location=0) out vec4 o;
void main(){o=vec4(c,mod(floor(gl_FragCoord.x),256.)/255.,mod(floor(gl_FragCoord.y),256.)/255.,1);}
