#ifndef _UI_H
#define _UI_H

// Desenho 2D por cima da cena (menus, painel de necessidades).
//
// Coordenadas de tela em NDC: x e y entre -1 e 1, y para cima.
// Os retângulos usam o mesmo cubo e shader da cena, mas com view e
// projection iguais à identidade: a matriz model leva o cubo direto para a
// tela. Desenhe todos os retângulos entre UI_Comecar() e UI_Terminar() e só
// depois os textos (o desenho de texto troca o programa de GPU).

#include <string>
#include <glm/vec3.hpp>

struct GLFWwindow;

void UI_Comecar();
void UI_Retangulo(float x0, float y0, float x1, float y1, glm::vec3 cor);
void UI_Terminar();

// Texto com a linha de base vertical centrada em y (cor preta).
void UI_Texto(GLFWwindow* window, const std::string& texto, float x, float y_centro);

// Medidas do texto em NDC
float UI_AlturaLinha(GLFWwindow* window);
float UI_LarguraCaractere(GLFWwindow* window);

// Posição do cursor em NDC
void UI_Cursor(GLFWwindow* window, float& x, float& y);

// Avisos rápidos no meio da tela ("+50 moedas", "Moedas insuficientes"...).
// Cada aviso aparece por alguns segundos e some aos poucos (baseado em dt).
// "bom" = fundo verde; senão, fundo vermelho.
void UI_Aviso(const std::string& texto, bool bom);
void UI_DesenharAvisos(GLFWwindow* window, float dt);

#endif // _UI_H
