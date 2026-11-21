#ifndef _COLLISIONS_H
#define _COLLISIONS_H

// Testes de intersecção usados no jogo:
//   - Caixa x caixa (AABB-AABB): móvel sendo posicionado x paredes/outros móveis
//   - Esfera x caixa:            personagem x paredes/móveis
//   - Raio x plano:              clique do mouse no chão (mover personagem/móvel)
//   - Raio x caixa:              clique do mouse em um móvel (selecionar)

#include <glm/vec3.hpp>

// Caixa alinhada aos eixos (Axis-Aligned Bounding Box)
struct AABB
{
    glm::vec3 min;
    glm::vec3 max;
};

struct Raio
{
    glm::vec3 origem;
    glm::vec3 direcao; // normalizada
};

// true se as duas caixas se sobrepõem (encostar não conta).
bool Intersecao_AABB_AABB(const AABB& a, const AABB& b);

// true se a esfera (centro, raio) intersecta a caixa.
bool Intersecao_Esfera_AABB(glm::vec3 centro, float raio, const AABB& caixa);

// Intersecção do raio com o plano horizontal y = altura.
// Se houver, retorna true e escreve em "t" a distância ao longo do raio.
bool Intersecao_Raio_PlanoY(const Raio& r, float altura, float& t);

// Intersecção do raio com a caixa (método dos "slabs").
// Se houver, retorna true e escreve em "t" a distância até a entrada na caixa.
bool Intersecao_Raio_AABB(const Raio& r, const AABB& caixa, float& t);

// true se o ponto (x, z) está dentro da projeção da caixa no plano XZ.
bool Intersecao_PontoXZ_AABB(float x, float z, const AABB& caixa);

#endif // _COLLISIONS_H
