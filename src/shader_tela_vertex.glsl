#version 330 core

// Triângulo que cobre a tela inteira, sem nenhum buffer de vértices: os 3
// vértices saem do índice gl_VertexID (0, 1, 2) -> (-1,-1), (3,-1), (-1,3).
// A parte que sai da tela é recortada (clipping). Usado pelo bloom.

out vec2 uv;

void main()
{
    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    uv = 0.5 * (p + 1.0);
    gl_Position = vec4(p, 0.0, 1.0);
}
