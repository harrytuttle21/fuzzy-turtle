#version 440
// Une forme, par-dessus les deux couches (voir src/shape.h : memes mesures, 900 points de haut). Licence : GPLv3.
// p : sorte, pleine, taille, nombre ; q : angle, grossissement du temps, format, eclair du strobe ; r : couleur ; s : points par pixel.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U { vec4 place; vec4 p; vec4 q; vec4 r; vec4 s; };
layout(binding = 1) uniform sampler2D t0;
layout(binding = 2) uniform sampler2D t1;
layout(binding = 3) uniform sampler2D t2;

float box(vec2 v, vec2 h) { vec2 d = abs(v) - h; return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0); }
float side(vec2 v, vec2 a, vec2 b, inout float inside)         // distance a un cote ; inside change de signe a chaque cote traverse
{
    vec2 e = b - a, w = v - a, d = w - e * clamp(dot(w, e) / dot(e, e), 0.0, 1.0);
    if ((a.y > v.y) != (b.y > v.y) && v.x < e.x * w.y / e.y + a.x) inside = -inside;
    return dot(d, d);
}
// Distance au bord, negative dedans. Rayon d'environ 100
float away(vec2 v)
{
    if (p.x < 0.5) return length(v) - 100.0;
    if (p.x < 1.5) return box(v, vec2(88.0));
    float inside = 1.0, d;
    if (p.x < 2.5)
    {
        d = min(side(v, vec2(0.0, -108.0), vec2(104.0, 72.0), inside), min(side(v, vec2(104.0, 72.0), vec2(-104.0, 72.0), inside), side(v, vec2(-104.0, 72.0), vec2(0.0, -108.0), inside)));
        return inside * sqrt(d);
    }
    if (p.x < 3.5)                                             // une branche sur cinq, repliee en deux : un seul cote a mesurer
    {
        float part = 1.2566371, a = atan(v.x, -v.y);
        a = abs(mod(a + part * 0.5, part) - part * 0.5);
        vec2 w = length(v) * vec2(sin(a), cos(a)), top = vec2(0.0, 110.0), low = 46.0 * vec2(sin(part * 0.5), cos(part * 0.5));
        vec2 e = low - top, c = w - top;
        float cross = e.x * c.y - e.y * c.x;
        return length(c - e * clamp(dot(c, e) / dot(e, e), 0.0, 1.0)) * (cross > 0.0 ? 1.0 : -1.0);
    }
    return min(box(v, vec2(34.0, 100.0)), box(v, vec2(100.0, 34.0)));
}

void main()
{
    vec2 v = (uv - 0.5) * vec2(900.0 * q.z, 900.0);
    float c = cos(q.x), n = sin(q.x);
    v = vec2(v.x * c + v.y * n, v.y * c - v.x * n) / q.y;
    float d = 1e6;
    int many = int(p.w + 0.5);
    if (p.x > 4.5)
    {
        // « nombre » bandes dans la hauteur ; elles continuent au-dela, pour remplir les coins quand elles tournent. Une seule : au centre
        float each = 900.0 / p.w, at = v.y + 450.0, near = many == 1 ? 0.0 : floor(at / each);
        for (float k = -1.0; k < 1.5; k += 1.0)
        {
            if (many == 1 && k != 0.0) continue;
            float one = abs(at - (near + k + 0.5) * each) - 0.5 * each * p.z;
            d = min(d, p.y > 0.5 ? one : abs(one) - 14.0);
        }
    }
    else
    {
        float k = p.z * (many == 1 ? 4.0 : 2.2), ring = many == 1 ? 0.0 : 290.0;
        for (int i = 0; i < 12; ++i)
        {
            if (i >= many) break;
            float a = 6.2831853 * float(i) / p.w - 1.5707963;
            vec2 w = v - ring * vec2(cos(a), sin(a));
            if (length(w) > 127.0 * k + 30.0) continue;        // loin de celle-ci : rien a calculer
            float one = away(w / k) * k;
            d = min(d, p.y > 0.5 ? one : abs(one) - 14.0);
        }
    }
    float there = clamp(0.5 - d * q.y / s.x, 0.0, 1.0);
    color = vec4(mix(r.rgb, vec3(1.0), q.w) * there, there);
}
