#version 440
// Un texte deja ecrit dans une image, par-dessus tout le reste (voir src/title.h : 900 points de haut). Licence : GPLv3.
// p : centre, largeur, hauteur, en points ; q : grossissement du temps, eclair du strobe, format de l'ecran, angle.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U { vec4 place; vec4 p; vec4 q; };
layout(binding = 1) uniform sampler2D t0;
layout(binding = 2) uniform sampler2D t1;
layout(binding = 3) uniform sampler2D t2;
void main()
{
    vec2 v = (uv - 0.5) * vec2(900.0 * q.z, 900.0);
    vec2 w = v - p.xy, t = vec2(cos(q.w), sin(q.w));
    vec2 at = vec2(w.x * t.x + w.y * t.y, w.y * t.x - w.x * t.y) / (q.x * p.zw) + 0.5;
    vec4 c = texture(t0, clamp(at, 0.0, 1.0));
    if (at.x < 0.0 || at.y < 0.0 || at.x > 1.0 || at.y > 1.0) c = vec4(0.0);
    color = vec4(mix(c.rgb, vec3(c.a), q.y), c.a);
}
