#ifndef _NECESSIDADES_H
#define _NECESSIDADES_H

// Necessidades do personagem e relógio do jogo, mostrados num painel na parte
// de baixo da tela.
//
// Cada necessidade vai de 0 (vazia, ruim) a 1 (cheia, ótima) e diminui com o
// tempo do jogo. As interações (comer, dormir, ir ao banheiro...) devem
// recuperá-las com Necessidades_Alterar().
//
// Relógio: 1 segundo real = 1 minuto no jogo (um dia dura 24 minutos reais),
// multiplicado pela velocidade escolhida com a tecla T (1x, 10x ou 60x).

struct GLFWwindow;

enum Necessidade
{
    FOME,      // sobe ao comer
    ENERGIA,   // sobe ao dormir
    BEXIGA,    // sobe ao usar o vaso sanitário
    HIGIENE,   // sobe ao lavar as mãos / tomar banho
    CONFORTO,  // sobe ao sentar ou deitar
    DIVERSAO,  // sobe com atividades de lazer
    NUM_NECESSIDADES
};

// Começa (ou recomeça, depois da morte) com necessidades e saúde iniciais.
void  Necessidades_Inicializar();

// Avança o relógio e diminui as necessidades (baseado em delta t).
// "esforco" = 0 parada, 1 andando, 2 andando no passo rápido: energia e
// conforto caem (1 + esforco) vezes mais rápido.
// "ocioso"  = personagem parada sem fazer nada: depois de uma hora do jogo
// assim, as necessidades começam a cair mais rápido (até o dobro).
void  Necessidades_Atualizar(float dt, float esforco, bool ocioso);

// Multiplicador atual da queda das necessidades (1 = normal, até 2 à toa)
float Necessidades_Ritmo();

float Necessidades_Valor(Necessidade n);
void  Necessidades_Alterar(Necessidade n, float delta); // limita entre 0 e 1

// Humor geral = média das necessidades + bônus temporário (0 a 1)
float Necessidades_Humor();

// Bônus temporário de humor (ex: depois do evento bônus da corrida). Some
// aos poucos com o passar do tempo do jogo.
void  Necessidades_BonusHumor(float bonus);

// Saúde (0 a 1), estilo bichinho virtual: cai enquanto alguma necessidade
// está zerada (mais rápido quanto mais necessidades zeradas) e se recupera
// devagar quando o personagem está bem cuidado. Saúde zero = morte.
float       Necessidades_Saude();
bool        Necessidades_Morto();
const char* Necessidades_CausaMorte(); // ex: "fome", "exaustao"

// Tela de fim de jogo: aparece pouco depois da morte (depois da animação da
// queda), com o tempo que a personagem sobreviveu, o recorde, as missões e
// as moedas. N recomeça o jogo do zero (veja KeyCallback em main.cpp).
bool        Necessidades_TelaFimDeJogo();
void        Necessidades_DesenharFimDeJogo(GLFWwindow* window);

// Hora do jogo
int   Relogio_Dia();
int   Relogio_Hora();
int   Relogio_Minuto();
float Relogio_MinutosTotais();       // minutos do jogo desde o dia 1, 00:00
int   Relogio_Velocidade();          // 1, 10 ou 60
void  Relogio_AlternarVelocidade();

// Painel na parte de baixo da tela
void  Necessidades_Desenhar(GLFWwindow* window);
float Necessidades_TopoPainel(GLFWwindow* window); // y (NDC) do topo do painel

#endif // _NECESSIDADES_H
