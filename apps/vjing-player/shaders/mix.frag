#version 440
// Les deux couches et le crossfader. q.x : 0 = A, 1 = B. Licence : GPLv3.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U { vec4 place; vec4 p; vec4 q; };
layout(binding = 1) uniform sampler2D t0;
layout(binding = 2) uniform sampler2D t1;
layout(binding = 3) uniform sampler2D t2;
void main() { color = vec4(mix(texture(t0, uv).rgb, texture(t1, uv).rgb, q.x), 1.0); }
