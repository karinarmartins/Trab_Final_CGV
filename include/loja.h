#ifndef _LOJA_H
#define _LOJA_H

// Moedas do personagem e loja de móveis.
//
// As moedas vêm do evento bônus (corrida de carro: cada moeda pega na
// estrada vai para a carteira) e dos prêmios das missões (missoes.h). Elas
// são gastas no catálogo da loja, que aparece na lateral direita da tela no
// modo decoração (tecla Tab):
//   - clique em um item (ou teclas 0 a 9): o móvel vai para a "mão", como
//     no modo decoração. Ele só é pago quando o jogador o solta em uma
//     posição válida; Esc cancela a compra sem custo.
//   - Delete com um móvel da casa na mão: vende o móvel por metade do preço.
//
// Valor da casa = soma dos preços de todos os móveis que estão nela.

#include <string>

#include "cena.h"

struct GLFWwindow;

void Loja_Inicializar(); // carteira inicial

int  Loja_Moedas();
void Loja_Ganhar(int moedas);
bool Loja_Gastar(int moedas); // false (e não gasta) se não houver moedas suficientes
void Loja_DefinirMoedas(int moedas); // ao carregar uma casa salva

// Preço de cada tipo de móvel (0 = não está à venda, ex: o carro) e quanto
// a loja paga por um móvel usado.
int         Loja_Preco(TipoMovel tipo);
int         Loja_PrecoVenda(TipoMovel tipo);
std::string Loja_Nome(TipoMovel tipo);

int Loja_ValorCasa();

// Catálogo (modo decoração). "y_topo" é a borda de cima do painel, em NDC.
// Retorna o item sob o cursor (x, y), ou -1. Use depois de desenhar o
// catálogo no quadro atual.
void Loja_DesenharCatalogo(GLFWwindow* window, float y_topo, float cx, float cy);
bool Loja_CursorNoCatalogo(float x, float y);
int  Loja_ItemNoCursor(float x, float y); // TipoMovel ou -1

// Tipo do atalho de teclado (0 a 9) ou -1
int Loja_ItemDaTecla(int tecla_numero);

#endif // _LOJA_H
