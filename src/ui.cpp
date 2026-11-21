// Desenho 2D por cima da cena. Veja ui.h.

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "ui.h"
#include "cena.h"      // inclui glad, que precisa vir antes do GLFW
#include "matrices.h"

#include <GLFW/glfw3.h>

// Definidos em main.cpp / textrendering.cpp
extern GLuint g_GpuProgramID;
extern GLint  g_view_uniform;
extern GLint  g_projection_uniform;
void  TextRendering_PrintString(GLFWwindow* window, const std::string& str, float x, float y, float scale);
float TextRendering_LineHeight(GLFWwindow* window);
float TextRendering_CharWidth(GLFWwindow* window);

void UI_Comecar()
{
    glUseProgram(g_GpuProgramID);
    glm::mat4 I = Matrix_Identity();
    glUniformMatrix4fv(g_view_uniform,       1, GL_FALSE, glm::value_ptr(I));
    glUniformMatrix4fv(g_projection_uniform, 1, GL_FALSE, glm::value_ptr(I));
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
}

// A cor é passada pelo uniform "highlight" com intensidade 1 (veja MAT_UI em
// shader_fragment.glsl). Como o shader aplica correção gamma no final,
// convertemos a cor desejada para o espaço linear.
void UI_Retangulo(float x0, float y0, float x1, float y1, glm::vec3 cor)
{
    glm::vec3 linear = glm::pow(cor, glm::vec3(2.2f));
    glUniform4f(g_highlight_uniform, linear.r, linear.g, linear.b, 1.0f);
    Cena_DesenharCaixa(Matrix_Identity(), MAT_UI, glm::vec3(x0, y0, 0.0f), glm::vec3(x1, y1, 0.01f));
}

void UI_Terminar()
{
    glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
    glEnable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
}

void UI_Texto(GLFWwindow* window, const std::string& texto, float x, float y_centro)
{
    TextRendering_PrintString(window, texto, x, y_centro - 0.3f * UI_AlturaLinha(window), 1.0f);
}

float UI_AlturaLinha(GLFWwindow* window)
{
    return TextRendering_LineHeight(window);
}

float UI_LarguraCaractere(GLFWwindow* window)
{
    return TextRendering_CharWidth(window);
}

void UI_Cursor(GLFWwindow* window, float& x, float& y)
{
    double mx, my;
    glfwGetCursorPos(window, &mx, &my);
    int largura, altura;
    glfwGetWindowSize(window, &largura, &altura);
    if (largura <= 0 || altura <= 0)
        largura = altura = 1;
    x = 2.0f * (float)mx / largura - 1.0f;
    y = 1.0f - 2.0f * (float)my / altura;
}
