#version 330 core

// Domo do céu (skybox). Desenhado com um programa de GPU próprio (veja
// DesenharCeu em main.cpp), antes da cena.
//
// A esfera unitária fica centrada na câmera: a matriz "view" chega aqui SEM
// a translação (só a rotação), então o céu nunca se aproxima nem se afasta.
// gl_Position.z = w faz a profundidade ser sempre 1 (o mais longe possível),
// e qualquer objeto da cena fica na frente do céu.

layout (location = 0) in vec4 model_coefficients;

uniform mat4 view;       // só a rotação da câmera
uniform mat4 projection;

// Direção (no mundo) do centro do domo até o vértice. Interpolada pelo
// rasterizador, é a direção do raio de visão de cada pixel (a câmera está
// no centro da esfera).
out vec3 direcao;

void main()
{
    direcao = model_coefficients.xyz;
    vec4 p = projection * view * vec4(model_coefficients.xyz, 1.0);
    gl_Position = p.xyww;
}
