#ifndef _DECORACAO_H
#define _DECORACAO_H

// Modo decoração (tecla Tab liga/desliga; a câmera vai para a vista de cima).
// Usa "mouse picking": o clique vira um raio que sai da câmera e passa pelo
// pixel do cursor.
//
//   - Clique esquerdo em um móvel: pega o móvel (raio x caixa).
//   - Mover o mouse: o móvel acompanha o ponto do chão sob o cursor
//     (raio x plano y = 0) -> TRANSLAÇÃO.
//   - Q / E: gira o móvel 90 graus -> ROTAÇÃO em torno do eixo Y.
//   - Clique esquerdo de novo: solta o móvel, se a posição for válida
//     (verde). Em vermelho = colide com parede/móvel, não pode soltar.
//   - Teclas 0 a 9: cria um móvel novo sob o cursor (já "na mão").
//   - Delete: remove o móvel que está na mão.
//   - Esc: cancela (o móvel volta para onde estava; um móvel novo some).

#include "collisions.h"

extern bool g_ModoDecoracao;

void Decoracao_AlternarModo();
bool Decoracao_Carregando();

// Chamadas pelos callbacks de main.cpp, com o raio do cursor do mouse.
void Decoracao_Clique(const Raio& raio);
void Decoracao_Atualizar(const Raio& raio); // todo quadro
void Decoracao_Tecla(int key, const Raio& raio);

#endif // _DECORACAO_H
