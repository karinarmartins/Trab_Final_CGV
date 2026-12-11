// Desenho 2D por cima da cena. Veja ui.h.

#include <algorithm>
#include <vector>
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
    glUniform1f(glGetUniformLocation(g_GpuProgramID, "emissao_hdr"), 1.0f); // interface sem bloom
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

// ---------------------------------------------------------------------------
// Avisos rápidos

struct Aviso
{
    std::string texto;
    bool        bom;
    float       tempo; // segundos desde que apareceu
};

static std::vector<Aviso> g_Avisos;
static const float DURACAO_AVISO = 3.0f;

void UI_Aviso(const std::string& texto, bool bom)
{
    g_Avisos.push_back({ texto, bom, 0.0f });
    if (g_Avisos.size() > 4)
        g_Avisos.erase(g_Avisos.begin());
}

void UI_DesenharAvisos(GLFWwindow* window, float dt)
{
    for (Aviso& a : g_Avisos)
        a.tempo += dt;
    g_Avisos.erase(std::remove_if(g_Avisos.begin(), g_Avisos.end(),
                                  [](const Aviso& a) { return a.tempo > DURACAO_AVISO; }),
                   g_Avisos.end());
    if (g_Avisos.empty())
        return;

    float lh = UI_AlturaLinha(window);
    float cw = UI_LarguraCaractere(window);

    // Um embaixo do outro, logo acima do meio da tela. Cada aviso sobe um
    // pouco e desbota no último meio segundo (mistura com o fundo).
    UI_Comecar();
    for (size_t i = 0; i < g_Avisos.size(); ++i)
    {
        const Aviso& a = g_Avisos[i];
        float y = 0.35f - 1.6f * lh * i + 0.05f * a.tempo / DURACAO_AVISO;
        float meia = 0.5f * cw * (a.texto.size() + 3);
        float some = std::min(1.0f, (DURACAO_AVISO - a.tempo) / 0.5f);
        glm::vec3 fundo = a.bom ? glm::vec3(0.78f, 0.93f, 0.78f) : glm::vec3(0.98f, 0.78f, 0.75f);
        glm::vec3 borda = a.bom ? glm::vec3(0.15f, 0.50f, 0.20f) : glm::vec3(0.60f, 0.15f, 0.12f);
        glm::vec3 claro(0.95f);
        UI_Retangulo(-meia - 0.006f, y - 0.65f * lh - 0.008f, meia + 0.006f, y + 0.65f * lh + 0.008f,
                     glm::mix(claro, borda, some));
        UI_Retangulo(-meia, y - 0.65f * lh, meia, y + 0.65f * lh, glm::mix(claro, fundo, some));
    }
    UI_Terminar();

    for (size_t i = 0; i < g_Avisos.size(); ++i)
    {
        const Aviso& a = g_Avisos[i];
        float y = 0.35f - 1.6f * lh * i + 0.05f * a.tempo / DURACAO_AVISO;
        UI_Texto(window, a.texto, -0.5f * cw * a.texto.size(), y);
    }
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
