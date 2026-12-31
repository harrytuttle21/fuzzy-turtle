#version 440
// Les effets d'une couche, en une passe. p : couleur, negatif, noir et blanc, grain ; q : VHS, kaleidoscope, temps, format ;
// r : miroir, decoupe, zoom, pixels ; s : posterisation, part de l'image d'avant qui reste (echo). t1 : l'image d'avant. Licence : GPLv3.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U { vec4 place; vec4 p; vec4 q; vec4 r; vec4 s; };
layout(binding = 1) uniform sampler2D t0;
layout(binding = 2) uniform sampler2D t1;
layout(binding = 3) uniform sampler2D t2;

float noise(vec2 x) { vec3 a = fract(vec3(x.xyx) * 0.1031); a += dot(a, a.yzx + 33.33); return fract((a.x + a.y) * a.z); }

void main()
{
    vec2 at = uv;                                              // de l'ecran vers le clip : les carres d'abord, le zoom en dernier
    if (r.w > 0.0)                                             // de 180 a 9 rangees de carres
    {
        float rows = floor(180.0 * pow(0.05, r.w) + 0.5);
        vec2 grid = vec2(floor(rows * q.w + 0.5), rows);
        at = (floor(at * grid) + 0.5) / grid;
    }
    if (r.y > 0.0)                                             // colonnes, rangees, puis carreaux : 2, 3 ou 4
    {
        float x = min(r.y * 3.0, 2.999), n = 2.0 + floor(fract(x) * 3.0);
        vec2 part = fract(at * n);
        if (x >= 2.0) at = part;                               // le clip entier, en petit
        else if (x >= 1.0) at.y = (part.y - 0.5) / n + 0.5;    // son milieu, a sa taille
        else at.x = (part.x - 0.5) / n + 0.5;
    }
    if (r.x > 0.0)                                             // gauche et droite, haut et bas, puis les deux
    {
        float x = min(r.x * 3.0, 2.999);
        if (x < 1.0 || x >= 2.0) at.x = 0.5 - abs(at.x - 0.5);
        if (x >= 1.0) at.y = 0.5 - abs(at.y - 0.5);
    }
    if (q.y > 0.0)                                             // six secteurs en miroir ; au-dela de 50, l'image se rapproche
    {
        vec2 c = (at - 0.5) * vec2(q.w, 1.0);
        float part = 6.2831853 / 6.0;
        float angle = mod(atan(c.y, c.x) + q.z * 0.15, part);
        angle = abs(angle - part * 0.5) + q.z * 0.08;          // et le morceau reflete tourne aussi
        float far = length(c) * (1.0 - 0.5 * max(0.0, q.y * 2.0 - 1.0));
        vec2 k = vec2(cos(angle), sin(angle)) * far / vec2(q.w, 1.0) + 0.5;
        k = 1.0 - abs(1.0 - mod(k, 2.0));                      // hors de l'image : en miroir
        at = mix(at, k, min(1.0, q.y * 2.0));
    }
    if (r.z > 0.0) at = (at - 0.5) / (1.0 + 2.0 * r.z) + 0.5;
    vec3 c;
    if (q.x > 0.0)
    {
        float tick = floor(q.z * 15.0);
        float row = floor(uv.y * 180.0);
        float band = smoothstep(0.06, 0.0, abs(fract(uv.y - q.z * 0.13) - 0.5));       // une bande qui monte
        at.x += ((noise(vec2(row, tick)) - 0.5) * 0.012 + band * (noise(vec2(row, tick + 7.0)) - 0.5) * 0.08) * q.x;
        float shift = 0.007 * q.x;
        c = vec3(texture(t0, at + vec2(shift, 0.0)).r, texture(t0, at).g, texture(t0, at - vec2(shift, 0.0)).b);
        float grey = dot(c, vec3(0.2126, 0.7152, 0.0722));
        c = mix(c, vec3(grey), 0.25 * q.x) * (1.0 - 0.3 * q.x * (0.5 + 0.5 * sin(uv.y * 240.0 * 6.2831853)));
        c += band * 0.10 * q.x;
    }
    else c = texture(t0, at).rgb;
    if (p.x > 0.0)                                             // tourne les teintes autour du gris, jusqu'a 300 degres
    {
        float a = p.x * 5.2359878;
        vec3 axis = vec3(0.57735027);
        c = c * cos(a) + cross(axis, c) * sin(a) + axis * dot(axis, c) * (1.0 - cos(a));
    }
    c = clamp(c, 0.0, 1.0);
    if (p.y > 0.0) c = abs(vec3(p.y) - c);                     // a mi-course : solarise, jamais un gris uni
    if (p.z > 0.0) c = mix(c, vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), p.z);
    if (p.w > 0.0) c += (noise(floor(uv * vec2(640.0 * q.w / 1.7777778, 360.0)) + floor(mod(q.z, 97.0) * 24.0) * vec2(17.0, 31.0)) - 0.5) * 0.7 * p.w;
    c = clamp(c, 0.0, 1.0);
    if (s.x > 0.0)                                             // de 8 a 2 valeurs par couleur
    {
        float n = floor(8.0 - 6.0 * s.x + 0.5);
        c = mix(c, min(floor(c * n), n - 1.0) / (n - 1.0), min(1.0, s.x * 5.0));
    }
    // Ce qui est clair laisse une trainee. Jamais plus sombre que l'image du moment ; le petit retrait : sans lui, une trace resterait toujours
    if (s.y > 0.0) c = max(c, mix(c, texture(t1, uv).rgb, s.y) - 1.0 / 255.0);
    color = vec4(c, 1.0);
}
