#version 440
// Recopie une image, en la reduisant proprement. q.xy : ecart entre les quatre points lus. Licence : GPLv3.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U { vec4 place; vec4 p; vec4 q; };
layout(binding = 1) uniform sampler2D t0;
layout(binding = 2) uniform sampler2D t1;
layout(binding = 3) uniform sampler2D t2;
void main()
{
    vec3 c = texture(t0, uv + q.xy).rgb + texture(t0, uv - q.xy).rgb + texture(t0, uv + vec2(q.x, -q.y)).rgb + texture(t0, uv + vec2(-q.x, q.y)).rgb;
    color = vec4(c * 0.25, 1.0);
}
