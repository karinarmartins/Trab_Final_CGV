#ifndef _SOMBRAS_H
#define _SOMBRAS_H

// Sombras do sol (e da lua) com shadow mapping.
//
// A cada quadro a cena é desenhada duas vezes:
//   1. Do ponto de vista do sol, com projeção ortográfica (a luz é
//      direcional), guardando só a profundidade em uma textura (o "mapa de
//      sombra"). Cada texel diz a que distância do sol está a primeira
//      superfície naquela direção.
//   2. Normalmente, da câmera. No fragment shader, cada ponto é levado para
//      o espaço do sol (matriz_sombra) e a profundidade dele é comparada com
//      a do mapa: se for maior, algo está entre o ponto e o sol, e o termo do
//      sol (difuso e especular) é cortado. As lâmpadas não fazem sombra.
//
// O mapa cobre um quadrado em volta do ponto que a câmera olha, e não a
// vizinhança inteira, para os texels ficarem pequenos (sombras nítidas).
// Usamos PCF (média de 3x3 comparações) para suavizar as bordas.

#include <glad/glad.h>
#include <glm/vec3.hpp>
#include <glm/mat4x4.hpp>

// Liga/desliga as sombras (tecla G)
extern bool g_SombrasLigadas;

// Cria a textura de profundidade e o framebuffer. "unidade" = unidade de
// textura onde o mapa fica (o shader lê de "MapaSombra").
void Sombras_Inicializar(GLuint unidade);

// Busca os uniforms usados pelas sombras (chamada ao (re)carregar os shaders)
void Sombras_BuscarUniforms(GLuint programa);

// Calcula a matriz do sol para este quadro. "centro" = ponto que a câmera
// olha; "raio" = metade do lado do quadrado coberto (metros); "direcao_luz" =
// sentido do chão para o sol.
void Sombras_Preparar(glm::vec3 centro, float raio, glm::vec3 direcao_luz);

// projection * view do sol (usada também no frustum culling do passo 1)
glm::mat4 Sombras_Matriz();

// Passo 1: troca para o framebuffer do mapa de sombra e envia a view e a
// projection do sol. Desenhe a cena entre Comecar e Terminar.
void Sombras_ComecarPasso();
// Volta para a janela (viewport de largura x altura pixels).
void Sombras_TerminarPasso(int largura, int altura);

// Passo 2: envia a matriz do sol e liga (ou desliga, na corrida) a leitura do
// mapa no shader. Chame com o programa principal em uso.
void Sombras_Usar(bool ativa);

#endif // _SOMBRAS_H
