#version 440
// Une image de video, vers des couleurs. p : genre (0 RGBA, 1 NV12, 2 I420), BT.601, plage complete, quarts de tour. Licence : GPLv3.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U { vec4 place; vec4 p; vec4 q; };
layout(binding = 1) uniform sampler2D t0;
layout(binding = 2) uniform sampler2D t1;
layout(binding = 3) uniform sampler2D t2;
void main()
{
    vec2 at = uv;
    if (p.w > 2.5) at = vec2(1.0 - uv.y, uv.x);
    else if (p.w > 1.5) at = 1.0 - uv;
    else if (p.w > 0.5) at = vec2(uv.y, 1.0 - uv.x);
    vec4 a = texture(t0, at);
    if (p.x < 0.5) { color = vec4(a.rgb * a.a, 1.0); return; }
    vec2 c = p.x < 1.5 ? texture(t1, at).rg : vec2(texture(t1, at).r, texture(t2, at).r);
    float y = a.r;
    c -= 128.0 / 255.0;
    if (p.z < 0.5) { y = (y - 16.0 / 255.0) * 255.0 / 219.0; c *= 255.0 / 224.0; }
    vec3 rgb = p.y > 0.5 ? vec3(y + 1.402 * c.y, y - 0.344136 * c.x - 0.714136 * c.y, y + 1.772 * c.x)
                         : vec3(y + 1.5748 * c.y, y - 0.187324 * c.x - 0.468124 * c.y, y + 1.8556 * c.x);
    color = vec4(clamp(rgb, 0.0, 1.0), 1.0);
}
