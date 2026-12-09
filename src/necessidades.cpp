// Necessidades do personagem, saúde, relógio do jogo e painel de estado.

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
#include <glm/glm.hpp>

#include "necessidades.h"
#include "ui.h"

static float g_Valor[NUM_NECESSIDADES];
static float g_Saude;
static bool  g_Morto;
static int   g_CausaMorte;      // necessidade que estava zerada quando morreu
static float g_MinutosJogo;     // minutos desde o início do dia 1, 00:00
static int   g_Velocidade = 1;
static float g_TempoAlerta = 0.0f; // para o aviso piscar
static float g_BonusHumor  = 0.0f; // soma ao humor; cai BONUS_QUEDA_POR_HORA

static const float BONUS_QUEDA_POR_HORA = 0.05f; // bônus de 0.3 dura ~6 h do jogo

static const char* NOMES[NUM_NECESSIDADES] = {
    "Fome", "Energia", "Bexiga", "Higiene", "Conforto", "Diversao"
};

// Como cada necessidade aparece na mensagem de morte
static const char* CAUSAS[NUM_NECESSIDADES] = {
    "fome", "exaustao", "problemas na bexiga", "falta de higiene", "desconforto", "tedio"
};

// Quanto cada necessidade cai por HORA do jogo (parado)
static const float QUEDA_POR_HORA[NUM_NECESSIDADES] = {
    0.060f, // fome:     ~16 h para esvaziar
    0.045f, // energia:  ~22 h
    0.100f, // bexiga:   ~10 h
    0.040f, // higiene:  ~25 h
    0.050f, // conforto: ~20 h
    0.070f, // diversão: ~14 h
};

// Saúde: quanto cai por hora para CADA necessidade zerada, e quanto se
// recupera por hora quando nenhuma está zerada e o humor está razoável.
static const float PERDA_SAUDE_POR_HORA       = 0.25f; // 1 necessidade zerada: ~4 h até morrer
static const float RECUPERACAO_SAUDE_POR_HORA = 0.10f;
static const float LIMITE_CRITICO             = 0.15f; // abaixo disso aparece o alerta

void Necessidades_Inicializar()
{
    g_Valor[FOME]     = 0.70f;
    g_Valor[ENERGIA]  = 0.85f;
    g_Valor[BEXIGA]   = 0.60f;
    g_Valor[HIGIENE]  = 0.80f;
    g_Valor[CONFORTO] = 0.75f;
    g_Valor[DIVERSAO] = 0.55f;
    g_Saude      = 1.0f;
    g_Morto      = false;
    g_CausaMorte = FOME;
    g_MinutosJogo = 8 * 60.0f; // começa às 08:00 do dia 1
    g_BonusHumor  = 0.0f;
}

void Necessidades_Atualizar(float dt, bool andando)
{
    g_TempoAlerta += dt;
    if (g_Morto)
        return; // o tempo para quando o personagem morre

    // 1 segundo real = 1 minuto do jogo (vezes a velocidade escolhida)
    float minutos = dt * g_Velocidade;
    g_MinutosJogo += minutos;
    float horas = minutos / 60.0f;

    g_BonusHumor = std::max(0.0f, g_BonusHumor - BONUS_QUEDA_POR_HORA * horas);

    for (int i = 0; i < NUM_NECESSIDADES; ++i)
    {
        float queda = QUEDA_POR_HORA[i];
        if (andando && (i == ENERGIA || i == CONFORTO))
            queda *= 2.0f; // andar cansa
        g_Valor[i] = std::max(0.0f, g_Valor[i] - queda * horas);
    }

    // Saúde (como num bichinho virtual): cada necessidade zerada faz a saúde
    // cair; se ninguém estiver zerada e o humor estiver bom, ela se recupera.
    int zeradas = 0;
    for (int i = 0; i < NUM_NECESSIDADES; ++i)
        if (g_Valor[i] <= 0.0f)
        {
            if (zeradas == 0)
                g_CausaMorte = i; // a primeira da lista é a causa principal
            zeradas++;
        }

    if (zeradas > 0)
        g_Saude -= PERDA_SAUDE_POR_HORA * zeradas * horas;
    else if (Necessidades_Humor() > 0.4f)
        g_Saude += RECUPERACAO_SAUDE_POR_HORA * horas;
    g_Saude = std::max(0.0f, std::min(1.0f, g_Saude));

    if (g_Saude <= 0.0f)
        g_Morto = true;
}

float Necessidades_Valor(Necessidade n)
{
    return g_Valor[n];
}

void Necessidades_Alterar(Necessidade n, float delta)
{
    if (g_Morto)
        return;
    g_Valor[n] = std::max(0.0f, std::min(1.0f, g_Valor[n] + delta));
}

float Necessidades_Humor()
{
    float soma = 0.0f;
    for (int i = 0; i < NUM_NECESSIDADES; ++i)
        soma += g_Valor[i];
    return std::min(1.0f, soma / NUM_NECESSIDADES + g_BonusHumor);
}

float Relogio_MinutosTotais()
{
    return g_MinutosJogo;
}

void Necessidades_BonusHumor(float bonus)
{
    g_BonusHumor = std::min(0.5f, g_BonusHumor + bonus);
}

float       Necessidades_Saude()      { return g_Saude; }
bool        Necessidades_Morto()      { return g_Morto; }
const char* Necessidades_CausaMorte() { return CAUSAS[g_CausaMorte]; }

int Relogio_Dia()    { return (int)(g_MinutosJogo / (24 * 60)) + 1; }
int Relogio_Hora()   { return ((int)g_MinutosJogo / 60) % 24; }
int Relogio_Minuto() { return (int)g_MinutosJogo % 60; }
int Relogio_Velocidade() { return g_Velocidade; }

void Relogio_AlternarVelocidade()
{
    g_Velocidade = (g_Velocidade == 1) ? 10 : (g_Velocidade == 10) ? 60 : 1;
}

// ---------------------------------------------------------------------------
// Painel

// Cor da barra: verde (cheia) -> amarelo -> vermelho (vazia)
static glm::vec3 CorDoValor(float v)
{
    const glm::vec3 verde(0.25f, 0.80f, 0.30f);
    const glm::vec3 amarelo(0.95f, 0.80f, 0.20f);
    const glm::vec3 vermelho(0.90f, 0.25f, 0.20f);
    if (v > 0.5f) return glm::mix(amarelo, verde, (v - 0.5f) * 2.0f);
    return glm::mix(vermelho, amarelo, v * 2.0f);
}

static void Barra(float x0, float y0, float x1, float y1, float valor)
{
    UI_Retangulo(x0 - 0.004f, y0 - 0.005f, x1 + 0.004f, y1 + 0.005f, glm::vec3(0.25f, 0.27f, 0.32f)); // moldura
    UI_Retangulo(x0, y0, x1, y1, glm::vec3(0.12f, 0.13f, 0.16f));                                   // fundo
    if (valor > 0.0f)
        UI_Retangulo(x0, y0, x0 + (x1 - x0) * valor, y1, CorDoValor(valor));
}

// Caixa com borda e texto centralizado (alerta e mensagem de morte)
static void CaixaDeTexto(GLFWwindow* window, const std::vector<std::string>& linhas, float y_centro,
                         glm::vec3 cor_fundo, glm::vec3 cor_borda)
{
    float lh = UI_AlturaLinha(window);
    float cw = UI_LarguraCaractere(window);
    size_t maior = 0;
    for (const std::string& l : linhas)
        maior = std::max(maior, l.size());

    float largura = (maior + 4) * cw;
    float altura  = (linhas.size() + 1.0f) * 1.3f * lh;
    float x0 = -largura / 2, x1 = largura / 2;
    float y0 = y_centro - altura / 2, y1 = y_centro + altura / 2;

    UI_Comecar();
    UI_Retangulo(x0 - 0.008f, y0 - 0.011f, x1 + 0.008f, y1 + 0.011f, cor_borda);
    UI_Retangulo(x0, y0, x1, y1, cor_fundo);
    UI_Terminar();

    for (size_t i = 0; i < linhas.size(); ++i)
    {
        float y = y1 - (i + 1.0f) * 1.3f * lh;
        UI_Texto(window, linhas[i], -(float)linhas[i].size() * cw / 2.0f, y);
    }
}

// Medidas do painel (dependem do tamanho da fonte)
static float AlturaLinhaPainel(GLFWwindow* window) { return 1.45f * UI_AlturaLinha(window); }

float Necessidades_TopoPainel(GLFWwindow* window)
{
    return -1.0f + 3.0f * AlturaLinhaPainel(window) + 0.9f * UI_AlturaLinha(window);
}

void Necessidades_Desenhar(GLFWwindow* window)
{
    float lh    = UI_AlturaLinha(window);
    float cw    = UI_LarguraCaractere(window);
    float linha = AlturaLinhaPainel(window);
    float topo  = Necessidades_TopoPainel(window);

    // Centro vertical de cada uma das 3 linhas do painel
    float y_linha[3];
    for (int i = 0; i < 3; ++i)
        y_linha[i] = topo - 0.45f * lh - linha * (i + 0.5f);
    float meia_barra = 0.32f * lh;

    // Colunas: bloco da esquerda (relógio, humor, saúde) e duas colunas de necessidades
    const float esq_x0 = -0.97f, esq_x1 = -0.40f;
    const float col_x[2] = { -0.34f, 0.34f };
    const float col_largura = 0.62f;
    float rotulo     = 9.0f * cw; // espaço para o nome da necessidade
    float rotulo_esq = 7.0f * cw; // "Humor" / "Saude"

    // --- Retângulos ---
    UI_Comecar();
    UI_Retangulo(-1.0f, -1.0f, 1.0f, topo, glm::vec3(0.30f, 0.38f, 0.55f));               // borda superior
    UI_Retangulo(-1.0f, -1.0f, 1.0f, topo - 0.01f, glm::vec3(0.86f, 0.89f, 0.94f));       // fundo
    UI_Retangulo(esq_x1 + 0.025f, -0.99f, esq_x1 + 0.03f, topo - 0.03f, glm::vec3(0.65f, 0.70f, 0.80f)); // divisória

    Barra(esq_x0 + rotulo_esq, y_linha[1] - meia_barra, esq_x1, y_linha[1] + meia_barra, Necessidades_Humor());
    Barra(esq_x0 + rotulo_esq, y_linha[2] - meia_barra, esq_x1, y_linha[2] + meia_barra, g_Saude);

    for (int i = 0; i < NUM_NECESSIDADES; ++i)
    {
        float x0 = col_x[i / 3] + rotulo;
        float x1 = col_x[i / 3] + col_largura;
        float y  = y_linha[i % 3];
        Barra(x0, y - meia_barra, x1, y + meia_barra, g_Valor[i]);
    }
    UI_Terminar();

    // --- Textos (depois dos retângulos) ---
    float humor = Necessidades_Humor();
    const char* estado = g_Morto ? "Morto"
                       : humor > 0.7f ? "Feliz" : humor > 0.45f ? "Normal" : humor > 0.25f ? "Chateado" : "Pessimo";
    char relogio[48];
    snprintf(relogio, sizeof(relogio), "Dia %d %02d:%02d %dx  %s", Relogio_Dia(), Relogio_Hora(), Relogio_Minuto(),
             g_Velocidade, estado);
    UI_Texto(window, relogio, esq_x0, y_linha[0]);
    UI_Texto(window, "Humor", esq_x0, y_linha[1]);
    UI_Texto(window, "Saude", esq_x0, y_linha[2]);

    for (int i = 0; i < NUM_NECESSIDADES; ++i)
        UI_Texto(window, NOMES[i], col_x[i / 3], y_linha[i % 3]);

    // --- Mensagem de morte ---
    if (g_Morto)
    {
        std::vector<std::string> msg;
        msg.push_back(std::string("Seu personagem morreu de ") + CAUSAS[g_CausaMorte] + ".");
        msg.push_back("Ninguem cuidou das necessidades dele a tempo.");
        msg.push_back("");
        msg.push_back("Aperte N para recomecar");
        CaixaDeTexto(window, msg, 0.52f, glm::vec3(0.92f, 0.86f, 0.86f), glm::vec3(0.45f, 0.10f, 0.10f));
        return;
    }

    // --- Alerta: necessidade mais baixa abaixo do limite crítico (pisca) ---
    int pior = 0;
    for (int i = 1; i < NUM_NECESSIDADES; ++i)
        if (g_Valor[i] < g_Valor[pior])
            pior = i;

    if (g_Valor[pior] < LIMITE_CRITICO)
    {
        float pulso = 0.5f + 0.5f * std::sin(g_TempoAlerta * 6.0f); // pisca, baseado em dt
        glm::vec3 fundo = glm::mix(glm::vec3(1.0f, 0.85f, 0.80f), glm::vec3(1.0f, 0.55f, 0.50f), pulso);

        std::vector<std::string> msg;
        if (g_Valor[pior] <= 0.0f)
            msg.push_back(std::string(NOMES[pior]) + " zerada! A saude esta caindo!");
        else
            msg.push_back(std::string(NOMES[pior]) + " critica! Cuide do personagem.");
        CaixaDeTexto(window, msg, topo + 1.6f * lh, fundo, glm::vec3(0.55f, 0.15f, 0.12f));
    }
}
