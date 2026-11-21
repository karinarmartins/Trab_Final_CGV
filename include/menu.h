#ifndef _MENU_H
#define _MENU_H

// Menu de ações que aparece ao clicar (modo jogo):
//   - no chão: opção "Vir aqui";
//   - em um móvel: as ações dele ("Comer", "Dormir", "Sentar"...).
// O personagem só age depois que o jogador escolhe uma opção. Clicar fora do
// menu, apertar Esc ou girar a câmera fecha o menu.
//
// Coordenadas de tela em NDC: x e y entre -1 e 1, y para cima.

#include <vector>
#include <glm/vec3.hpp>

#include "personagem.h"

struct GLFWwindow;

// Abre o menu na posição (x, y) da tela. "destino" é o ponto do chão
// clicado e "movel" o índice do móvel clicado (ou -1).
void Menu_Abrir(float x, float y, glm::vec3 destino, int movel, const std::vector<Acao>& opcoes);
void Menu_Fechar();
bool Menu_Aberto();

glm::vec3 Menu_Destino();
int       Menu_Movel();

// Trata um clique com o menu aberto: executa a opção clicada (se houver) e
// fecha o menu.
void Menu_Clique(GLFWwindow* window, float x, float y);

// Animação de abertura (baseada em delta t).
void Menu_Atualizar(float dt);

// Desenha o menu por cima da cena. (cx, cy) = cursor, para destacar a opção.
void Menu_Desenhar(GLFWwindow* window, float cx, float cy);

#endif // _MENU_H
