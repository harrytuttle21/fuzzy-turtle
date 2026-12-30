#version 440
// Les deux couches et le crossfader. q : crossfader (0 = A, 1 = B), fusion, eclair du strobe. Licence : GPLv3.
// Aux deux bouts, une couche est toujours seule ; au milieu, la fusion est entiere.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U { vec4 place; vec4 p; vec4 q; };
layout(binding = 1) uniform sampler2D t0;
layout(binding = 2) uniform sampler2D t1;
layout(binding = 3) uniform sampler2D t2;
void main()
{
    vec3 a = texture(t0, uv).rgb, b = texture(t1, uv).rgb, c;
    float wa = min(1.0, 2.0 - 2.0 * q.x), wb = min(1.0, 2.0 * q.x);
    if (q.y < 0.5) c = mix(a, b, q.x);
    else if (q.y < 1.5) c = a * wa + b * wb;
    else if (q.y < 2.5) c = 1.0 - (1.0 - a * wa) * (1.0 - b * wb);
    else if (q.y < 3.5) c = mix(vec3(1.0), a, wa) * mix(vec3(1.0), b, wb);
    else c = abs(a * wa - b * wb);
    color = vec4(mix(clamp(c, 0.0, 1.0), vec3(1.0), q.z), 1.0);
}
