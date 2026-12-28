#!/bin/sh
# the shaders of vk.cc, as numbers: shaders.sh OUTPUT.h. Needs glslangValidator
set -e; O=$1; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; : > "$O"
s() { cat > "$T/$1.$2"; glslangValidator -V --target-env vulkan1.1 --vn "spv_$1" -o "$T/o.h" "$T/$1.$2" > "$T/log" || { cat "$T/log"; exit 1; }; cat "$T/o.h" >> "$O"; }
s sum comp <<'G'
#version 450
layout(local_size_x=64) in; layout(std430,binding=0) buffer A{ uint a[]; }; layout(std430,binding=1) buffer B{ uint b[]; }; layout(push_constant) uniform P{ uint k; };
shared uint s[64];
void main(){ uint i=gl_GlobalInvocationID.x; s[gl_LocalInvocationID.x]=a[i]; barrier(); b[i]=s[63u-gl_LocalInvocationID.x]*k+i; }
G
s count comp <<'G'
#version 450
layout(local_size_x=64) in; layout(std430,binding=0) buffer A{ uint a[]; }; layout(std430,binding=1) buffer B{ uint b[]; }; layout(push_constant) uniform P{ uint k; };
void main(){ atomicAdd(b[0],1u); atomicMax(b[1],gl_GlobalInvocationID.x); }
G
s table comp <<'G'
#version 450
layout(local_size_x=64) in; layout(std430,binding=0) buffer A{ uint a[]; }; layout(std430,binding=1) buffer B{ uint b[]; };
const uint t[32]=uint[](3u,1u,4u,1u,5u,9u,2u,6u,5u,3u,5u,8u,9u,7u,9u,3u,2u,3u,8u,4u,6u,2u,6u,4u,3u,3u,8u,3u,2u,7u,9u,5u);
void main(){ uint i=gl_GlobalInvocationID.x; b[i]=t[int(a[i])]; }
G
s tri vert <<'G'
#version 450
layout(location=0) in vec4 p; layout(location=1) in vec4 c; layout(location=0) out vec4 o; layout(location=1) out vec2 t; layout(push_constant) uniform P{ vec4 m; };
void main(){ gl_Position=vec4(p.xy*m.xy+m.zw,p.z,1); o=c; t=p.xy*.5+.5; }
G
s col frag <<'G'
#version 450
layout(location=0) in vec4 c; layout(location=0) out vec4 o; void main(){ o=c; }
G
s tex frag <<'G'
#version 450
layout(location=0) in vec4 c; layout(location=1) in vec2 t; layout(location=0) out vec4 o; layout(binding=2) uniform sampler2D s; void main(){ o=texture(s,t); }
G
s many vert <<'G'
#version 450
layout(location=0) out vec4 o; layout(push_constant) uniform P{ vec4 m; };
void main(){ int q=gl_VertexIndex/3,n=int(m.x); vec2 b=vec2(q%n,(q/n)%n); vec2 v=vec2(gl_VertexIndex%3==1?1.9:0.,gl_VertexIndex%3==2?1.9:0.); gl_Position=vec4((b+v)/float(n)*2.-1.,.5,1); o=vec4(0,1,float(q&1),1); }
G
