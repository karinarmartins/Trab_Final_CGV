#ifndef _MISSOES_H
#define _MISSOES_H

// Objetivo do jogo: uma sequência de missões, mostrada no painel do canto
// superior direito. Cada missão concluída dá um prêmio em moedas (que podem
// ser gastas na loja, veja loja.h). A última missão é a "casa dos sonhos":
// mobiliar a casa até ela atingir um valor alvo. Ao concluí-la aparece a
// tela de vitória, e depois o jogo continua livre.
//
// Algumas missões são verificadas a cada quadro (humor, necessidades,
// móveis da casa) e outras dependem de eventos avisados pelo resto do jogo
// (fim de uma corrida, compra de um móvel).

#include "cena.h"

struct GLFWwindow;

void Missoes_Inicializar();

// Verifica as missões que dependem do estado atual (chamada todo quadro).
void Missoes_Atualizar(float dt);

// Quantas missões já foram concluídas e quantas existem (tela de fim de jogo)
int  Missoes_Concluidas();
int  Missoes_Total();

// Eventos
void Missoes_EventoCorrida(int moedas_coletadas);
void Missoes_EventoCompra(TipoMovel tipo);

// Painel no canto superior direito, com borda de cima em y_topo (NDC).
// Retorna a borda de baixo do painel (para desenhar o catálogo da loja
// embaixo dele).
float Missoes_DesenharPainel(GLFWwindow* window, float y_topo);

// Tela de vitória (por cima de tudo). Enter ou Espaço fecha.
bool Missoes_TelaVitoria();
void Missoes_DesenharVitoria(GLFWwindow* window);
void Missoes_Tecla(int key);

#endif // _MISSOES_H
