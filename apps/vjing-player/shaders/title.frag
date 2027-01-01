#version 440
// Un texte deja ecrit dans une image (voir src/title.h : 900 points de haut). Licence : GPLv3.
// p : centre, largeur, hauteur, en points ; q : grossissement du temps, eclair du strobe, format de l'ecran, angle.
// r : mouvement (1 vague, 2 glitch, 3 machine a ecrire), puis ses reglages ; s : ce qui est deja ecrit, et 1 si l'ecriture est verticale.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U { vec4 place; vec4 p; vec4 q; vec4 r; vec4 s; };
layout(binding = 1) uniform sampler2D t0;
layout(binding = 2) uniform sampler2D t1;
layout(binding = 3) uniform sampler2D t2;

vec4 ink(vec2 at)
{
    vec4 c = texture(t0, clamp(at, 0.0, 1.0));
    return at.x < 0.0 || at.y < 0.0 || at.x > 1.0 || at.y > 1.0 ? vec4(0.0) : c;
}
float chance(float n) { return fract(sin(n * 12.9898) * 43758.5453); }
void main()
{
    vec2 v = (uv - 0.5) * vec2(900.0 * q.z, 900.0);
    vec2 w = v - p.xy, t = vec2(cos(q.w), sin(q.w));
    vec2 at = vec2(w.x * t.x + w.y * t.y, w.y * t.x - w.x * t.y) / (q.x * p.zw) + 0.5;
    vec4 c;
    if (r.x < 0.5) c = ink(at);
    else if (r.x < 1.5)                                        // r.y : hauteur ; r.z : ou elle en est ; r.w : combien de vagues
    {
        if (s.w > 0.5) at.x += r.y * sin(6.2831853 * r.w * at.y - r.z);
        else at.y += r.y * sin(6.2831853 * r.w * at.x - r.z);
        c = ink(at);
    }
    else if (r.x < 2.5)                                        // r.y : decalage ; r.z : tirage ; r.w : bandes qui sautent, ou non
    {
        float band = floor(at.y * p.w / 26.0), jump = chance(band + r.z * 7.0);
        at.x += r.w * step(0.55, jump) * (chance(band * 3.0 + r.z) * 2.0 - 1.0) * 2.0 * r.y;
        float red = ink(at - vec2(r.y, 0.0)).a, cyan = ink(at + vec2(r.y, 0.0)).a;
        vec4 under = vec4(1.0, 0.0, 0.235, 1.0) * red;
        under += (1.0 - under.a) * vec4(0.0, 0.9, 1.0, 1.0) * cyan;
        c = ink(at);
        c += (1.0 - c.a) * under;
    }
    else
    {
        vec2 a = s.w > 0.5 ? at : at.yx;                       // a.x : d'une ligne a l'autre ; a.y : le long de la ligne
        c = a.x < s.x || (a.x < s.y && a.y < s.z) ? ink(at) : vec4(0.0);
    }
    color = vec4(mix(c.rgb, vec3(c.a), q.y), c.a);
}
