#ifndef _AMBIENTE_H
#define _AMBIENTE_H

// Vida em volta da casa (tudo baseado em delta t):
//   - Trânsito: carros de cores variadas passam pela rua nos dois sentidos,
//     com as rodas girando. Mantêm distância do carro da frente, desviam do
//     carro do personagem estacionado e param se o personagem estiver na rua.
//   - Pássaros: de dia, bandos em formação de V atravessam o céu, batendo
//     as asas e planando (modelo hierárquico: corpo -> asas).
// Os postes da rua (que acendem à noite) ficam em cena.cpp, e o céu em
// DesenharCeu (main.cpp).

#include <glm/vec3.hpp>

void Ambiente_Inicializar();

// "posicao_personagem": para os carros pararem se ele estiver na rua
void Ambiente_Atualizar(float dt, glm::vec3 posicao_personagem);

// Desenha carros e pássaros. Depois de Cena_Desenhar() (que envia as luzes).
void Ambiente_Desenhar();

#endif // _AMBIENTE_H
