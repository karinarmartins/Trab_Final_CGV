git rebase --continue// Menu de ações desenhado em 2D por cima da cena (veja ui.h).

#include <cmath>
#include <string>
#include <algorithm>

#include "menu.h"
#include "ui.h"

static bool              g_Aberto = false;
static float             g_X, g_Y;      // ponto da tela onde o jogador clicou
static glm::vec3         g_Destino;
static int               g_Movel = -1;
static std::vector<Acao> g_Opcoes;
static float             g_Escala = 0.0f; // 0 -> 1 durante a animação de abertura

void Menu_Abrir(float x, float y, glm::vec3 destino, int movel, const std::vector<Acao>& opcoes)
{
    g_Aberto  = !opcoes.empty();
    g_X       = x;
    g_Y       = y;
    g_Destino = destino;
    g_Movel   = movel;
    g_Opcoes  = opcoes;
    g_Escala  = 0.0f;
}

void Menu_Fechar()
{
    g_Aberto = false;
}

bool Menu_Aberto()
{
    return g_Aberto;
}

glm::vec3 Menu_Destino()
{
    return g_Destino;
}

int Menu_Movel()
{
    return g_Movel;
}

void Menu_Atualizar(float dt)
{
    if (g_Aberto)
        g_Escala = std::min(1.0f, g_Escala + 8.0f * dt); // abre em ~0.12 s
}

// Retângulo da opção i em NDC (já considerando a animação). As opções ficam
// empilhadas acima do ponto clicado, para não cobrir o marcador.
static void RetanguloOpcao(GLFWwindow* window, int i, float& x0, float& y0, float& x1, float& y1)
{
    float cw = UI_LarguraCaractere(window);
    float lh = UI_AlturaLinha(window);

    size_t maior = 0;
    for (Acao a : g_Opcoes)
        maior = std::max(maior, Personagem_NomeAcao(a, g_Movel).size());

    float largura = (maior + 3) * cw * g_Escala;
    float altura  = 1.9f * lh * g_Escala;
    float espaco  = 0.4f * lh * g_Escala;
    int   n       = (int)g_Opcoes.size();

    // Centro da pilha de opções, mantido dentro da tela
    float total = n * altura + (n - 1) * espaco;
    float cx = std::max(-1.0f + largura / 2, std::min(1.0f - largura / 2, g_X));
    float base = std::max(-1.0f, std::min(1.0f - total, g_Y + 0.8f * lh));

    // Opção 0 em cima
    float yi = base + total - i * (altura + espaco);
    x0 = cx - largura / 2;  x1 = cx + largura / 2;
    y1 = yi;                y0 = yi - altura;
}

static bool Dentro(float x, float y, float x0, float y0, float x1, float y1)
{
    return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

void Menu_Clique(GLFWwindow* window, float x, float y)
{
    if (!g_Aberto)
        return;

    for (int i = 0; i < (int)g_Opcoes.size(); ++i)
    {
        float x0, y0, x1, y1;
        RetanguloOpcao(window, i, x0, y0, x1, y1);
        if (Dentro(x, y, x0, y0, x1, y1))
        {
            if (g_Opcoes[i] == ACAO_IR)
                Personagem_DefinirDestino(g_Destino);
            else
                Personagem_IniciarAcao(g_Opcoes[i], g_Movel);
            break;
        }
    }
    Menu_Fechar();
}

void Menu_Desenhar(GLFWwindow* window, float cx, float cy)
{
    if (!g_Aberto)
        return;

    int n = (int)g_Opcoes.size();
    float bx = 0.006f, by = bx * 1.33f; // espessura da borda

    UI_Comecar();
    for (int i = 0; i < n; ++i)
    {
        float x0, y0, x1, y1;
        RetanguloOpcao(window, i, x0, y0, x1, y1);
        bool sobre = Dentro(cx, cy, x0, y0, x1, y1);
        UI_Retangulo(x0 - bx, y0 - by, x1 + bx, y1 + by, glm::vec3(0.10f, 0.20f, 0.45f)); // borda
        UI_Retangulo(x0, y0, x1, y1, sobre ? glm::vec3(1.00f, 0.92f, 0.45f)               // cursor em cima
                                           : glm::vec3(0.72f, 0.85f, 1.00f));              // normal
    }
    UI_Terminar();

    // Textos centralizados (só depois que a animação termina, para não "pular")
    if (g_Escala >= 1.0f)
    {
        for (int i = 0; i < n; ++i)
        {
            float x0, y0, x1, y1;
            RetanguloOpcao(window, i, x0, y0, x1, y1);
            std::string texto = Personagem_NomeAcao(g_Opcoes[i], g_Movel);
            float largura_texto = texto.size() * UI_LarguraCaractere(window);
            UI_Texto(window, texto, (x0 + x1) / 2 - largura_texto / 2, (y0 + y1) / 2);
        }
    }
}
