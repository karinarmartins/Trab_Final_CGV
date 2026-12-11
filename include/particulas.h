#ifndef _PARTICULAS_H
#define _PARTICULAS_H

// Sistema de partículas: muitos pontos pequenos com posição, velocidade e
// tempo de vida, atualizados com delta t (gravidade, arrasto do ar, quique
// no chão) e desenhados como "billboards": quadrados (plane.obj) sempre
// virados para a câmera, com a borda suavizada no fragment shader
// (MAT_PARTICULA). Fumaça e vapor usam transparência (alpha blending);
// faíscas somam luz (blending aditivo) e brilham.
//
// Usado na corrida (faíscas e fumaça nas batidas, fumaça dos pneus
// patinando, respingos da chuva) e na casa (água do chuveiro, vapor da
// panela).

#include <glm/vec3.hpp>
#include <glm/mat4x4.hpp>

enum TipoParticula
{
    PART_FAISCA,   // laranja, brilha, cai e quica no chão
    PART_FUMACA,   // cinza, sobe devagar e cresce
    PART_VAPOR,    // branca e pequena, sobe e some rápido
    PART_AGUA,     // gota azulada que cai (chuveiro)
    PART_RESPINGO, // gotinha que pula do chão molhado
    NUM_TIPOS_PARTICULA
};

// Solta "quantidade" partículas em "posicao", com velocidade média
// "velocidade" e uma variação aleatória de até "dispersao" m/s em cada eixo.
void Particulas_Emitir(TipoParticula tipo, glm::vec3 posicao, glm::vec3 velocidade, float dispersao, int quantidade);

void Particulas_Atualizar(float dt);

// Desenha todas (depois da cena opaca). Não desenha nada no passo do mapa
// de sombra.
void Particulas_Desenhar(const glm::mat4& view);

// Remove todas (ao trocar de cena: casa <-> corrida)
void Particulas_Limpar();

#endif // _PARTICULAS_H
