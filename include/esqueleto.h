#ifndef _ESQUELETO_H
#define _ESQUELETO_H

// Animação esquelética da personagem (skinning).
//
// O arquivo data/models/personagem.skin (gerado por
// tools/converter_personagem_quaternius.py) tem:
//   - o esqueleto: 65 ossos em hierarquia (cada osso tem um pai), com a
//     transformação local de repouso e a inversa da matriz de "bind";
//   - as malhas (corpo, cabelo, olhos, vestido, sapatos): cada vértice tem
//     até 4 ossos e pesos;
//   - as animações (clips): transformação local de cada osso a cada quadro.
//
// A cada quadro, a pose (transformação local de cada osso) é amostrada dos
// clips com interpolação entre quadros e misturada entre clips. As matrizes
// globais são calculadas descendo a hierarquia (modelo hierárquico: global
// do osso = global do pai * local do osso), e o vertex shader deforma cada
// vértice com a média ponderada das matrizes dos seus ossos (linear blend
// skinning). Veja shader_vertex.glsl.

#include <vector>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

// Transformação local (translação e rotação em quatérnio x, y, z, w) de cada osso
struct PoseEsqueleto
{
    std::vector<glm::vec3> t;
    std::vector<glm::vec4> q;
};

// Rotação extra de um osso, em volta da articulação, com o eixo dado no
// espaço do modelo (x = lado esquerdo da personagem, y = cima, z = frente).
// Os ossos filhos acompanham. Usada para animações feitas no código (comer,
// lavar as mãos) e para ajustar as pernas ao assento.
struct AjusteOsso
{
    int       osso;
    glm::vec3 eixo;
    float     angulo;
};

// Medidas calculadas pelo conversor
struct MedidasPersonagem
{
    float altura_salto;     // quanto o corpo sobe por causa do salto alto
    float assento_y;        // no clip "Sitting_Idle_Loop": altura de baixo do quadril
    float assento_z;        // ... e posição z da bacia
    float velocidade_andar; // metros por segundo do clip "Walk_Loop"
    float costas;           // distância das costas até o eixo do corpo (deitada)
    float comprimento_coxa; // do quadril ao joelho (calculado do esqueleto)
};

bool  Esqueleto_Carregar(const char* arquivo);
int   Esqueleto_Clip(const char* nome);   // índice do clip, -1 se não existe
float Esqueleto_Duracao(int clip);        // segundos
int   Esqueleto_Osso(const char* nome);   // índice do osso, -1 se não existe
const MedidasPersonagem& Esqueleto_Medidas();

// Pose do clip no instante t (segundos). repetir: o clip é um laço.
void Esqueleto_Amostrar(int clip, float t, bool repetir, PoseEsqueleto& pose);

// out = a misturada com b (f = 0: só a; f = 1: só b)
void Esqueleto_Misturar(const PoseEsqueleto& a, const PoseEsqueleto& b, float f, PoseEsqueleto& out);

// Matriz global (no espaço do modelo da personagem) do osso na pose dada,
// com os ajustes. Usada para prender objetos à mão (comida, lixo).
glm::mat4 Esqueleto_MatrizOsso(const PoseEsqueleto& pose, const std::vector<AjusteOsso>& ajustes, int osso);

// Desenha todas as malhas da personagem na pose dada. olhos = false esconde
// os olhos (piscando ou dormindo: aparecem as pálpebras pintadas na pele).
void Esqueleto_Desenhar(const glm::mat4& model, const PoseEsqueleto& pose,
                        const std::vector<AjusteOsso>& ajustes, bool olhos);

#endif // _ESQUELETO_H
