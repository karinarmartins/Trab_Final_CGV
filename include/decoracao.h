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
//   - Catálogo da loja (lateral direita) ou teclas 0 a 9: compra um móvel
//     novo, que aparece sob o cursor (já "na mão"). Ele é pago ao ser
//     solto (veja loja.h).
//   - Delete: vende o móvel que está na mão (metade do preço); um móvel
//     recém-comprado e ainda não solto é só devolvido.
//   - Esc: cancela (o móvel volta para onde estava; um móvel novo some,
//     sem custo).
// O carro fica na rua e não faz parte da decoração.

#include "collisions.h"

extern bool g_ModoDecoracao;

void Decoracao_AlternarModo();
bool Decoracao_Carregando();

// Chamadas pelos callbacks de main.cpp, com o raio do cursor do mouse.
void Decoracao_Clique(const Raio& raio);
void Decoracao_Atualizar(const Raio& raio); // todo quadro
void Decoracao_Tecla(int key, const Raio& raio);

// Começa a compra de um móvel do catálogo (fica na mão do jogador).
void Decoracao_Comprar(int tipo, const Raio& raio); // tipo = TipoMovel

// Avisa que o móvel de índice "indice" saiu de g_Moveis fora do modo
// decoração (ex: lixo recolhido pelo personagem): ajusta os índices
// guardados (móvel na mão, enfeites que vão junto).
void Decoracao_MovelRemovido(int indice);

#endif // _DECORACAO_H
