// Moedas e loja de móveis. Veja loja.h.

#include <cstdio>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>
#include <glm/glm.hpp>

#include "loja.h"
#include "ui.h"

#include <GLFW/glfw3.h>

static const int MOEDAS_INICIAIS = 0;

static int g_Moedas = MOEDAS_INICIAIS;

struct ItemLoja
{
    TipoMovel   tipo;
    const char* nome; // sem acentos: a fonte do texto não tem esses caracteres
    int         preco;
    int         tecla; // atalho 0 a 9, ou -1
};

// Catálogo, do mais barato para o mais caro
static const ItemLoja ITENS[] = {
    { LIXEIRA,        "Lixeira",            25, -1 },
    { VASO_PLANTA,    "Vaso de planta",     30, -1 },
    { CADEIRA,        "Cadeira",            40,  2 },
    { LUMINARIA,      "Luminaria",          60,  9 },
    { ESTATUA,        "Estatua de coelho",  80, -1 },
    { MESA,           "Mesa",               90,  1 },
    { PIA,            "Pia",               110,  8 },
    { VASO_SANITARIO, "Vaso sanitario",    120,  7 },
    { CHUVEIRO,       "Chuveiro",          150, -1 },
    { SOFA,           "Sofa",              180,  3 },
    { TELEVISAO,      "Televisao",         200,  0 },
    { CAMA,           "Cama",              220,  4 },
    { BALCAO,         "Balcao da cozinha", 240,  6 },
    { GELADEIRA,      "Geladeira",         260,  5 },
};
static const int NUM_ITENS = sizeof(ITENS) / sizeof(ITENS[0]);

static const ItemLoja* Item(TipoMovel tipo)
{
    for (const ItemLoja& it : ITENS)
        if (it.tipo == tipo)
            return &it;
    return nullptr;
}

void Loja_Inicializar()
{
    g_Moedas = MOEDAS_INICIAIS;
}

int Loja_Moedas()
{
    return g_Moedas;
}

void Loja_Ganhar(int moedas)
{
    g_Moedas += moedas;
}

void Loja_DefinirMoedas(int moedas)
{
    g_Moedas = std::max(0, moedas);
}

bool Loja_Gastar(int moedas)
{
    if (moedas > g_Moedas)
        return false;
    g_Moedas -= moedas;
    return true;
}

int Loja_Preco(TipoMovel tipo)
{
    const ItemLoja* it = Item(tipo);
    return it ? it->preco : 0;
}

int Loja_PrecoVenda(TipoMovel tipo)
{
    return Loja_Preco(tipo) / 2;
}

std::string Loja_Nome(TipoMovel tipo)
{
    const ItemLoja* it = Item(tipo);
    return it ? it->nome : "";
}

int Loja_ValorCasa()
{
    int total = 0;
    for (const Movel& m : g_Moveis)
        total += Loja_Preco(m.tipo);
    return total;
}

int Loja_ItemDaTecla(int tecla_numero)
{
    for (const ItemLoja& it : ITENS)
        if (it.tecla == tecla_numero)
            return it.tipo;
    return -1;
}

// ---------------------------------------------------------------------------
// Catálogo

// Posição do painel e das linhas no último quadro desenhado (usada pelos
// cliques, que chegam entre um quadro e outro)
static float g_X0 = 2.0f, g_X1 = 2.0f, g_Y0 = 0.0f, g_Y1 = 0.0f;
static float g_LinhaY[NUM_ITENS];
static float g_MeiaLinha = 0.0f;

bool Loja_CursorNoCatalogo(float x, float y)
{
    return x >= g_X0 && x <= g_X1 && y >= g_Y0 && y <= g_Y1;
}

int Loja_ItemNoCursor(float x, float y)
{
    if (!Loja_CursorNoCatalogo(x, y))
        return -1;
    for (int i = 0; i < NUM_ITENS; ++i)
        if (y >= g_LinhaY[i] - g_MeiaLinha && y <= g_LinhaY[i] + g_MeiaLinha)
            return ITENS[i].tipo;
    return -1;
}

void Loja_DesenharCatalogo(GLFWwindow* window, float y_topo, float cx, float cy)
{
    float lh = UI_AlturaLinha(window);
    float cw = UI_LarguraCaractere(window);

    const int colunas = 30;
    float passo = 1.25f * lh;
    g_X1 = 0.995f;
    g_X0 = g_X1 - cw * (colunas + 2);
    g_Y1 = y_topo;
    g_MeiaLinha = 0.5f * passo;

    // Cabeçalho (2 linhas), itens, rodapé (2 linhas)
    float y_cab1  = y_topo - 0.9f * lh;
    float y_cab2  = y_cab1 - lh;
    float y_item0 = y_cab2 - 1.4f * lh;
    for (int i = 0; i < NUM_ITENS; ++i)
        g_LinhaY[i] = y_item0 - passo * i;
    float y_rod1 = g_LinhaY[NUM_ITENS - 1] - 1.4f * lh;
    float y_rod2 = y_rod1 - lh;
    g_Y0 = y_rod2 - 0.8f * lh;

    int sob_cursor = Loja_ItemNoCursor(cx, cy);

    const glm::vec3 borda(0.30f, 0.38f, 0.55f), fundo(0.86f, 0.89f, 0.94f);
    UI_Comecar();
    UI_Retangulo(g_X0 - 0.006f, g_Y0 - 0.008f, g_X1 + 0.004f, g_Y1 + 0.008f, borda);
    UI_Retangulo(g_X0, g_Y0, g_X1, g_Y1, fundo);
    UI_Retangulo(g_X0, y_cab2 - 0.7f * lh, g_X1, g_Y1, glm::vec3(0.74f, 0.80f, 0.90f));
    for (int i = 0; i < NUM_ITENS; ++i)
    {
        bool pode = ITENS[i].preco <= g_Moedas;
        glm::vec3 cor;
        if (ITENS[i].tipo == sob_cursor)
            cor = pode ? glm::vec3(0.62f, 0.86f, 0.62f) : glm::vec3(0.95f, 0.66f, 0.62f);
        else
            cor = pode ? glm::vec3(0.93f, 0.95f, 0.98f) : glm::vec3(0.88f, 0.84f, 0.84f);
        UI_Retangulo(g_X0 + 0.01f, g_LinhaY[i] - 0.45f * passo, g_X1 - 0.01f, g_LinhaY[i] + 0.45f * passo, cor);
    }
    UI_Terminar();

    char buf[64];
    float x_texto = g_X0 + cw;
    UI_Texto(window, "LOJA DE MOVEIS", x_texto, y_cab1);
    snprintf(buf, sizeof(buf), "Suas moedas: %d", g_Moedas);
    UI_Texto(window, buf, x_texto, y_cab2);

    for (int i = 0; i < NUM_ITENS; ++i)
    {
        const ItemLoja& it = ITENS[i];
        std::string tecla = it.tecla >= 0 ? "[" + std::to_string(it.tecla) + "] " : "    ";
        UI_Texto(window, tecla + it.nome, x_texto, g_LinhaY[i]);
        snprintf(buf, sizeof(buf), "%d", it.preco);
        UI_Texto(window, buf, g_X1 - cw * (strlen(buf) + 1), g_LinhaY[i]);
    }

    UI_Texto(window, "Clique: comprar e posicionar", x_texto, y_rod1);
    UI_Texto(window, "Del: vender (metade do preco)", x_texto, y_rod2);
}
