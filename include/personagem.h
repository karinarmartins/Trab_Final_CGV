#ifndef _PERSONAGEM_H
#define _PERSONAGEM_H

// Personagem controlado pelo jogador.
//   - Clique no chão + "Vir aqui": anda em linha reta até o ponto clicado.
//   - Clique em um móvel: menu com as ações dele (comer, dormir, ...). O
//     personagem anda até o móvel e executa a animação da ação, que
//     recupera a necessidade correspondente.
//   - Setas (ou WASD na câmera do personagem): anda na direção pressionada.
// Paredes, plantas e móveis bloqueiam o caminho (teste esfera x caixa); ao
// bater, o personagem tenta "deslizar" ao longo do obstáculo.

#include <string>
#include <vector>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "cena.h"

enum Acao
{
    ACAO_IR,          // "Vir aqui"
    ACAO_COMER,       // geladeira
    ACAO_DORMIR,      // cama
    ACAO_USAR_VASO,   // vaso sanitário
    ACAO_LAVAR_MAOS,  // pia
    ACAO_SENTAR,      // cadeira, sofá
    ACAO_ASSISTIR_TV, // sofá (liga a TV)
    ACAO_LIGAR_TV,    // televisão (liga/desliga)
    ACAO_LIGAR_LUZ,   // luminária (acende/apaga)
    ACAO_DIRIGIR,     // carro: começa o evento bônus (corrida)
};

enum EstadoPersonagem
{
    EST_LIVRE,       // parado ou andando
    EST_USANDO,      // executando a animação de uma ação
    EST_TERMINANDO,  // voltando da pose da ação (levantando, saindo da cama)
};

struct Personagem
{
    glm::vec3 posicao;     // pés do personagem (y = 0)
    float     rotacao_y;   // direção para onde está virado
    glm::vec3 destino;     // ponto de destino do clique
    bool      tem_destino;
    float     fase_passo;  // fase da animação de caminhada (radianos)
    float     balanco;     // amplitude atual da caminhada (0 = parado, 1 = andando)

    // Ação
    EstadoPersonagem estado;
    bool          acao_pendente; // andando até o móvel para fazer "acao"
    Acao          acao;
    int           movel;
    InfoInteracao info;
    float         tempo_acao;    // segundos desde o início da ação
    float         pose;          // 0 = em pé, 1 = na pose da ação (animado com dt)
};

extern Personagem g_Personagem;

void Personagem_Inicializar();

// Define um ponto do chão para onde o personagem deve andar.
void Personagem_DefinirDestino(glm::vec3 destino);

// Ações disponíveis para um móvel (pode ser vazia) e o texto de cada uma.
std::vector<Acao> Personagem_AcoesDoMovel(int movel);
std::string       Personagem_NomeAcao(Acao acao);

// Manda o personagem andar até o móvel e executar a ação.
void Personagem_IniciarAcao(Acao acao, int movel);

// Texto da atividade atual ("Dormindo", "Comendo"...) ou "" se nenhuma.
std::string Personagem_Atividade();

// Atualiza posição, ação e animação. "entrada" é a direção (x, z) no mundo
// pedida pelo teclado, ou (0, 0) se nenhuma tecla está pressionada.
void Personagem_Atualizar(float dt, glm::vec2 entrada);

// Caixa do personagem (para clicar nele com o mouse)
AABB Personagem_AABB();

void Personagem_Desenhar();

#endif // _PERSONAGEM_H
