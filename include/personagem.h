#ifndef _PERSONAGEM_H
#define _PERSONAGEM_H

// Personagem controlado pelo jogador.
//   - Clique no chão + "Vir aqui": anda em linha reta até o ponto clicado.
//   - Clique em um móvel: menu com as ações dele (comer, dormir, ...). O
//     personagem anda até o móvel e executa a animação da ação, que
//     recupera a necessidade correspondente.
// O personagem é controlado só pelo mouse (não anda pelo teclado).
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
    // Lixo: recolher do chão -> jogar na lixeira da casa; lixeira cheia ->
    // levar o saco para fora -> jogar na lixeira da rua
    ACAO_RECOLHER_LIXO,     // lixo no chão
    ACAO_JOGAR_NA_LIXEIRA,  // (automática, depois de recolher) lixeira da casa
    ACAO_LEVAR_LIXO_FORA,   // lixeira da casa: tira o saco
    ACAO_JOGAR_FORA,        // (automática) lixeira da rua
    ACAO_TOMAR_BANHO, // chuveiro
    ACAO_COZINHAR,    // balcão da cozinha: demora, mas mata a fome de vez
    ACAO_LER,         // sofá, cadeira: diversão aos poucos
    ACAO_COCHILAR,    // sofá: recupera um pouco de energia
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

    float         tempo_morte;   // segundos desde que morreu (animação de queda)

    int           carregando_lixo; // lixos na mão (0 = nenhum; > 1 = saco cheio)
    int           lixo_na_mao;     // qual lixo (veja Cena_VariacaoLixo), quando é um só
};

extern Personagem g_Personagem;

// Passo rápido (tecla F): a personagem anda 1.75x mais rápido, com a
// animação de caminhada acelerada junto, e gasta mais energia.
extern bool g_PassoRapido;
float Personagem_Velocidade(); // metros por segundo, conforme o passo

void Personagem_Inicializar();

// Define um ponto do chão para onde o personagem deve andar.
void Personagem_DefinirDestino(glm::vec3 destino);

// Ações disponíveis para um móvel (pode ser vazia) e o texto de cada uma.
std::vector<Acao> Personagem_AcoesDoMovel(int movel);
// O texto de ligar/desligar depende do estado do móvel, se "movel" >= 0.
std::string       Personagem_NomeAcao(Acao acao, int movel = -1);

// Manda o personagem andar até o móvel e executar a ação.
void Personagem_IniciarAcao(Acao acao, int movel);

// Avisa que o móvel de índice "indice" foi retirado de g_Moveis (vendido):
// se o personagem estava usando ou indo usar esse móvel, ele para.
void Personagem_MovelRemovido(int indice);

// Avisa que o móvel de índice "indice" foi pego no modo decoração: se o
// personagem estava usando ou indo usar esse móvel, ele para e fica em pé.
void Personagem_MovelMovido(int indice);

// Texto da atividade atual ("Dormindo", "Comendo"...) ou "" se nenhuma.
std::string Personagem_Atividade();

// Atualiza posição, ação e animação (tudo baseado em delta t).
void Personagem_Atualizar(float dt);

// true durante o banho e no vaso sanitário (inclusive entrando e saindo):
// a tela borra a personagem em volta de "centro" (como no The Sims, veja
// bloom.h). "centro" = centro do corpo, onde ela está desenhada.
bool Personagem_MomentoPrivado(glm::vec3& centro);

// Caixa do personagem (para clicar nele com o mouse)
AABB Personagem_AABB();

void Personagem_Desenhar();

#endif // _PERSONAGEM_H
