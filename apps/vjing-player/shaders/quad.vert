#version 440
// Un rectangle, sans sommets a envoyer. uv : 0,0 = en haut a gauche de l'image. Licence : GPLv3.
layout(location = 0) out vec2 uv;
layout(std140, binding = 0) uniform U { vec4 place; vec4 p; vec4 q; };   // place : largeur, hauteur, sens du haut
void main()
{
    uv = vec2(float(gl_VertexIndex & 1), float(gl_VertexIndex >> 1));
    gl_Position = vec4((uv.x * 2.0 - 1.0) * place.x, (1.0 - uv.y * 2.0) * place.y * place.z, 0.0, 1.0);
}
