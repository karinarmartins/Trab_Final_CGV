// Missões e objetivo final do jogo. Veja missoes.h.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <glm/glm.hpp>

#include "missoes.h"
#include "loja.h"
#include "necessidades.h"
#include "ui.h"

#include <GLFW/glfw3.h>

// Definida em textrendering.cpp
void TextRendering_PrintString(GLFWwindow* window, const std::string& str, float x, float y, float scale);

enum IdMissao
{
    M_PRIMEIRA_CORRIDA,
    M_PRIMEIRA_COMPRA,
    M_HUMOR,
    M_PLANTAS,
    M_PILOTO,
    M_ROTINA,
    M_CASA_SONHOS,
    NUM_MISSOES
};

struct Missao
{
    const char* titulo;
    const char* descricao; // sem acentos: a fonte do texto não tem esses caracteres
    int         premio;    // moedas
};

static const int   MOEDAS_PRIMEIRA_CORRIDA = 15;
static const int   MOEDAS_PILOTO           = 60;
static const float HORAS_HUMOR             = 4.0f;
static const float LIMITE_HUMOR            = 0.7f;
static const int   PLANTAS                 = 3;
static const float LIMITE_ROTINA           = 0.7f;
static const int   VALOR_CASA_SONHOS       = 2000;

static const Missao MISSOES[NUM_MISSOES] = {
    { "Primeiro passeio",   "Clique no carro vermelho na rua, escolha Dirigir e pegue 15 moedas em uma corrida.", 50 },
    { "Cara nova",          "Aperte Tab, escolha um movel no catalogo da loja e coloque-o na casa.",               40 },
    { "De bem com a vida",  "Mantenha o humor acima de 70% por 4 horas seguidas do jogo.",                        80 },
    { "Cantinho verde",     "Tenha 3 vasos de planta na casa.",                                                    60 },
    { "Piloto de primeira", "Pegue 60 moedas em uma unica corrida.",                                              100 },
    { "Tudo em dia",        "Deixe Fome, Energia, Bexiga e Higiene acima de 70% ao mesmo tempo.",                  80 },
    { "Casa dos sonhos",    "Mobilie a casa ate ela valer 2000 moedas.",                                            0 },
};

static int   g_Atual;            // missão atual (NUM_MISSOES = todas concluídas)
static int   g_MelhorCorrida;    // mais moedas em uma corrida desde o início da missão atual
static float g_MinutosHumor;     // minutos seguidos com humor alto
static float g_MinutoAnterior;   // relógio do jogo no quadro anterior
static bool  g_TelaVitoria;
static float g_TempoVitoria;
static int   g_DiaVitoria;

void Missoes_Inicializar()
{
    g_Atual          = 0;
    g_MelhorCorrida  = 0;
    g_MinutosHumor   = 0.0f;
    g_MinutoAnterior = Relogio_MinutosTotais();
    g_TelaVitoria    = false;
    g_TempoVitoria   = 0.0f;
    g_DiaVitoria     = 0;
}

int Missoes_Concluidas()
{
    return std::min(g_Atual, (int)NUM_MISSOES);
}

int Missoes_Total()
{
    return NUM_MISSOES;
}

static void Concluir()
{
    const Missao& m = MISSOES[g_Atual];
    if (g_Atual == M_CASA_SONHOS)
    {
        g_TelaVitoria  = true;
        g_TempoVitoria = 0.0f;
        g_DiaVitoria   = Relogio_Dia();
    }
    else
    {
        Loja_Ganhar(m.premio);
        UI_Aviso(std::string("Missao concluida: ") + m.titulo + "  +" + std::to_string(m.premio) + " moedas", true);
    }

    g_Atual += 1;
    g_MelhorCorrida = 0;
    g_MinutosHumor  = 0.0f;
}

static int ContarMoveis(TipoMovel tipo)
{
    int n = 0;
    for (const Movel& m : g_Moveis)
        if (m.tipo == tipo)
            ++n;
    return n;
}

static int NecessidadesEmDia()
{
    const Necessidade basicas[4] = { FOME, ENERGIA, BEXIGA, HIGIENE };
    int n = 0;
    for (Necessidade b : basicas)
        if (Necessidades_Valor(b) > LIMITE_ROTINA)
            ++n;
    return n;
}

void Missoes_Atualizar(float dt)
{
    if (g_TelaVitoria)
        g_TempoVitoria += dt;

    // Minutos do jogo passados desde o quadro anterior (o relógio pode
    // estar acelerado com a tecla T)
    float agora   = Relogio_MinutosTotais();
    float minutos = std::max(0.0f, agora - g_MinutoAnterior);
    g_MinutoAnterior = agora;

    if (g_Atual >= NUM_MISSOES || Necessidades_Morto())
    {
        g_MinutosHumor = 0.0f;
        return;
    }

    switch (g_Atual)
    {
        case M_HUMOR:
            if (Necessidades_Humor() > LIMITE_HUMOR)
                g_MinutosHumor += minutos;
            else
                g_MinutosHumor = 0.0f;
            if (g_MinutosHumor >= HORAS_HUMOR * 60.0f)
                Concluir();
            break;
        case M_PLANTAS:
            if (ContarMoveis(VASO_PLANTA) >= PLANTAS)
                Concluir();
            break;
        case M_ROTINA:
            if (NecessidadesEmDia() == 4)
                Concluir();
            break;
        case M_CASA_SONHOS:
            if (Loja_ValorCasa() >= VALOR_CASA_SONHOS)
                Concluir();
            break;
        default:
            break;
    }
}

void Missoes_EventoCorrida(int moedas_coletadas)
{
    if (g_Atual >= NUM_MISSOES)
        return;
    g_MelhorCorrida = std::max(g_MelhorCorrida, moedas_coletadas);
    if ((g_Atual == M_PRIMEIRA_CORRIDA && moedas_coletadas >= MOEDAS_PRIMEIRA_CORRIDA) ||
        (g_Atual == M_PILOTO && moedas_coletadas >= MOEDAS_PILOTO))
        Concluir();
}

void Missoes_EventoCompra(TipoMovel tipo)
{
    if (g_Atual == M_PRIMEIRA_COMPRA)
        Concluir();
}

// ---------------------------------------------------------------------------
// Painel

// Progresso da missão atual: texto e fração (0 a 1; -1 = sem barra)
static std::string Progresso(float& frac)
{
    char buf[80];
    frac = -1.0f;
    switch (g_Atual)
    {
        case M_PRIMEIRA_CORRIDA:
            frac = std::min(1.0f, g_MelhorCorrida / (float)MOEDAS_PRIMEIRA_CORRIDA);
            snprintf(buf, sizeof(buf), "Melhor corrida: %d/%d moedas", g_MelhorCorrida, MOEDAS_PRIMEIRA_CORRIDA);
            return buf;
        case M_PILOTO:
            frac = std::min(1.0f, g_MelhorCorrida / (float)MOEDAS_PILOTO);
            snprintf(buf, sizeof(buf), "Melhor corrida: %d/%d moedas", g_MelhorCorrida, MOEDAS_PILOTO);
            return buf;
        case M_HUMOR:
            frac = std::min(1.0f, g_MinutosHumor / (HORAS_HUMOR * 60.0f));
            snprintf(buf, sizeof(buf), "Humor alto ha %.1f de %.0f horas", g_MinutosHumor / 60.0f, HORAS_HUMOR);
            return buf;
        case M_PLANTAS:
        {
            int n = ContarMoveis(VASO_PLANTA);
            frac = std::min(1.0f, n / (float)PLANTAS);
            snprintf(buf, sizeof(buf), "Vasos de planta: %d/%d", n, PLANTAS);
            return buf;
        }
        case M_ROTINA:
        {
            int n = NecessidadesEmDia();
            frac = n / 4.0f;
            snprintf(buf, sizeof(buf), "Necessidades acima de 70%%: %d/4", n);
            return buf;
        }
        case M_CASA_SONHOS:
        {
            int v = Loja_ValorCasa();
            frac = std::min(1.0f, v / (float)VALOR_CASA_SONHOS);
            snprintf(buf, sizeof(buf), "Valor da casa: %d/%d", v, VALOR_CASA_SONHOS);
            return buf;
        }
        default:
            return "";
    }
}

// Quebra o texto em linhas de no máximo "largura" caracteres
static std::vector<std::string> Quebrar(const std::string& texto, size_t largura)
{
    std::vector<std::string> linhas;
    std::string linha, palavra;
    for (size_t i = 0; i <= texto.size(); ++i)
    {
        if (i == texto.size() || texto[i] == ' ')
        {
            if (!linha.empty() && linha.size() + 1 + palavra.size() > largura)
            {
                linhas.push_back(linha);
                linha.clear();
            }
            linha += (linha.empty() ? "" : " ") + palavra;
            palavra.clear();
        }
        else
            palavra += texto[i];
    }
    if (!linha.empty())
        linhas.push_back(linha);
    return linhas;
}

float Missoes_DesenharPainel(GLFWwindow* window, float y_topo)
{
    float lh = UI_AlturaLinha(window);
    float cw = UI_LarguraCaractere(window);
    const size_t colunas = 38;

    char buf[96];
    std::vector<std::string> linhas;
    snprintf(buf, sizeof(buf), "Moedas: %d   Valor da casa: %d", Loja_Moedas(), Loja_ValorCasa());
    std::string cabecalho = buf;

    float frac = -1.0f;
    std::string progresso;
    if (g_Atual < NUM_MISSOES)
    {
        const Missao& m = MISSOES[g_Atual];
        snprintf(buf, sizeof(buf), "MISSAO %d/%d: %s", g_Atual + 1, NUM_MISSOES, m.titulo);
        linhas.push_back(buf);
        for (const std::string& l : Quebrar(m.descricao, colunas))
            linhas.push_back(l);
        progresso = Progresso(frac);
        if (m.premio > 0)
            snprintf(buf, sizeof(buf), "Premio: %d moedas", m.premio);
        else
            snprintf(buf, sizeof(buf), "Objetivo final!");
        linhas.push_back(buf);
    }
    else
    {
        linhas.push_back("Todas as missoes concluidas!");
        snprintf(buf, sizeof(buf), "Casa dos sonhos no dia %d.", g_DiaVitoria);
        linhas.push_back(buf);
    }

    // Layout: cabeçalho, linhas da missão, barra de progresso
    float x1 = 0.995f;
    float x0 = x1 - cw * (colunas + 2);
    float y_cab = y_topo - 0.9f * lh;
    float y_l0  = y_cab - 1.5f * lh;
    float y_prog  = y_l0 - lh * linhas.size() - 0.2f * lh;
    float y_barra = y_prog - 1.0f * lh;
    float y_fundo = (frac >= 0.0f ? y_barra : y_prog) - 0.8f * lh;
    if (progresso.empty())
        y_fundo = y_l0 - lh * (linhas.size() - 1) - 0.8f * lh;

    const glm::vec3 borda(0.30f, 0.38f, 0.55f), fundo(0.86f, 0.89f, 0.94f);
    UI_Comecar();
    UI_Retangulo(x0 - 0.006f, y_fundo - 0.008f, x1 + 0.004f, y_topo + 0.008f, borda);
    UI_Retangulo(x0, y_fundo, x1, y_topo, fundo);
    UI_Retangulo(x0, y_cab - 0.7f * lh, x1, y_topo, glm::vec3(0.97f, 0.86f, 0.45f)); // faixa dourada (moedas)
    if (frac >= 0.0f)
    {
        float bx0 = x0 + cw, bx1 = x1 - cw;
        UI_Retangulo(bx0 - 0.004f, y_barra - 0.33f * lh, bx1 + 0.004f, y_barra + 0.33f * lh, glm::vec3(0.25f, 0.27f, 0.32f));
        UI_Retangulo(bx0, y_barra - 0.28f * lh, bx1, y_barra + 0.28f * lh, glm::vec3(0.12f, 0.13f, 0.16f));
        if (frac > 0.0f)
            UI_Retangulo(bx0, y_barra - 0.28f * lh, bx0 + (bx1 - bx0) * frac, y_barra + 0.28f * lh,
                         glm::vec3(0.30f, 0.65f, 0.95f));
    }
    UI_Terminar();

    float xt = x0 + cw;
    UI_Texto(window, cabecalho, xt, y_cab);
    for (size_t i = 0; i < linhas.size(); ++i)
        UI_Texto(window, linhas[i], xt, y_l0 - lh * i);
    if (!progresso.empty())
        UI_Texto(window, progresso, xt, y_prog);

    return y_fundo - 0.008f;
}

// ---------------------------------------------------------------------------
// Tela de vitória

bool Missoes_TelaVitoria()
{
    return g_TelaVitoria;
}

void Missoes_Tecla(int key)
{
    bool fechar = (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_SPACE);
    if (g_TelaVitoria && fechar && g_TempoVitoria > 0.8f)
        g_TelaVitoria = false;
}

void Missoes_DesenharVitoria(GLFWwindow* window)
{
    if (!g_TelaVitoria)
        return;

    float lh = UI_AlturaLinha(window);
    float cw = UI_LarguraCaractere(window);

    char buf[96];
    std::vector<std::string> linhas;
    linhas.push_back("Todas as missoes foram concluidas.");
    snprintf(buf, sizeof(buf), "A casa vale %d moedas: e a casa dos sonhos!", Loja_ValorCasa());
    linhas.push_back(buf);
    snprintf(buf, sizeof(buf), "Conquistada no dia %d.", g_DiaVitoria);
    linhas.push_back(buf);
    linhas.push_back("");
    linhas.push_back("O jogo continua: compre, decore e cuide da personagem.");
    linhas.push_back("[Enter] continuar");

    const std::string titulo = "VITORIA!";
    const float escala = 3.0f;
    size_t maior = 0;
    for (const std::string& l : linhas)
        maior = std::max(maior, l.size());
    float meia = 0.5f * cw * (maior + 6);
    float y_titulo = 0.12f + 0.5f * lh * linhas.size() + 1.2f * lh * escala * 0.5f;
    float topo  = y_titulo + 1.0f * lh * escala;
    float baixo = y_titulo - 1.2f * lh * escala * 0.5f - lh * (linhas.size() + 1.0f);

    // Pulsa devagar (baseado no tempo desde que a tela apareceu)
    float pulso = 0.5f + 0.5f * std::sin(g_TempoVitoria * 3.0f);
    UI_Comecar();
    UI_Retangulo(-meia - 0.012f, baixo - 0.016f, meia + 0.012f, topo + 0.016f,
                 glm::mix(glm::vec3(0.75f, 0.55f, 0.10f), glm::vec3(0.98f, 0.80f, 0.25f), pulso));
    UI_Retangulo(-meia, baixo, meia, topo, glm::vec3(0.98f, 0.95f, 0.86f));
    UI_Terminar();

    float largura_titulo = cw * escala * titulo.size();
    TextRendering_PrintString(window, titulo, -0.5f * largura_titulo, y_titulo - 0.3f * lh * escala, escala);
    float y = y_titulo - 1.2f * lh * escala * 0.5f - lh;
    for (const std::string& l : linhas)
    {
        UI_Texto(window, l, -0.5f * cw * l.size(), y);
        y -= lh;
    }
}
