#ifndef _CAMERA_H
#define _CAMERA_H

// Três câmeras:
//   - CASA (look-at, estilo The Sims, é a inicial): orbita um ponto do chão.
//            Botão direito + arrastar: para os lados gira em volta da casa,
//            para cima/baixo inclina entre vista de lado e vista de cima.
//            Rodinha: zoom. WASD: arrasta o ponto de foco pelo chão.
//            É também a câmera do modo decoração (vista de cima).
//   - PERSONAGEM (look-at): sempre olha para o personagem e o segue
//            suavemente. Botão direito + arrastar gira em volta dele,
//            rodinha aproxima/afasta. Ativada também ao clicar no personagem.
//   - LIVRE: voa pela cena. WASD move, Espaço/Ctrl sobe/desce,
//            botão direito + arrastar gira, rodinha anda para frente/trás.
// A tecla C alterna entre elas (casa -> personagem -> livre).
//
// Toda troca de câmera é animada: a posição percorre uma curva de Bézier
// cúbica (P0 = posição atual, P3 = posição da nova câmera, P1 e P2 elevados
// e afastados), formando um arco por cima da cena.

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

struct GLFWwindow;

enum TipoCamera { CAMERA_CASA, CAMERA_PERSONAGEM, CAMERA_LIVRE };

extern TipoCamera g_TipoCamera;

void Camera_Inicializar();

// Troca de câmera com transição em curva de Bézier
void Camera_Alternar();               // tecla C
void Camera_Definir(TipoCamera nova);

// Modo decoração: true leva a câmera da casa para a vista de cima;
// false volta para a câmera que estava ativa antes.
void Camera_VistaDeCima(bool ativar);

// Movimento pelo teclado, acompanhamento do personagem e transições.
// Todas as velocidades são multiplicadas por dt.
void Camera_Atualizar(GLFWwindow* window, float dt, glm::vec3 posicao_personagem);

// Rotação pelo mouse (dx, dy em pixels) e rodinha.
void Camera_Girar(float dx, float dy);
void Camera_Rodinha(float delta);

glm::mat4 Camera_MatrizView();
glm::vec4 Camera_Posicao();

// Vetor "para frente" da câmera projetado no chão (y = 0), normalizado.
// Usado para o personagem andar na direção em que a câmera olha.
glm::vec3 Camera_FrenteHorizontal();

#endif // _CAMERA_H
