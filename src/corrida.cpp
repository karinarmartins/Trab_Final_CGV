// Evento bônus: corrida de carro em uma estrada infinita. Veja corrida.h.
//
// Sistema de coordenadas da corrida: a estrada segue o eixo z e o carro anda
// no sentido -z. As 3 faixas ficam centradas em x = -2.6, 0 e +2.6.
//
// A estrada "infinita" é dividida em blocos de TAM_BLOCO metros: a cada quadro
// desenhamos só os blocos entre a câmera e o horizonte (escondido pela
// neblina). O cenário de cada bloco (árvores, postes, casas) é sorteado por
// uma função de hash do índice do bloco, então é sempre o mesmo para o mesmo
// bloco, sem precisar guardar nada na memória.
//
// Obstáculos e moedas são gerados em "linhas" à frente do carro e removidos
// quando ficam para trás.

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "corrida.h"
#include "cena.h" // inclui glad, que precisa vir antes do GLFW
#include "matrices.h"
#include "collisions.h"
#include "necessidades.h"
#include "loja.h"
#include "missoes.h"
#include "ui.h"
#include "cenario.h" // casas, árvores 3D, cercas... da beira da estrada

#include <GLFW/glfw3.h>

// Definida em textrendering.cpp
void TextRendering_PrintString(GLFWwindow* window, const std::string& str, float x, float y, float scale);

static const float PI             = 3.14159265f;
static const float TEMPO_EVENTO   = 60.0f;  // duração da corrida (segundos)
static const float TEMPO_CONTAGEM = 3.0f;   // contagem regressiva "3, 2, 1"
static const int   VIDAS          = 3;
static const float LARGURA_FAIXA  = 2.6f;
static const float MEIA_PISTA     = 1.5f * LARGURA_FAIXA; // borda da pista (x)
static const float TAM_BLOCO      = 24.0f;  // comprimento de um bloco da estrada
static const float VISTA_FRENTE   = 200.0f; // até onde a estrada é gerada/desenhada
static const float RAIO_RODA      = 0.34f;
static const float RAIO_MOEDA     = 0.42f;

// ---------------------------------------------------------------------------
// Estado

enum Fase { FASE_CONTAGEM, FASE_CORRENDO, FASE_FIM };

enum TipoObstaculo { OBS_CONE, OBS_CAIXAS, OBS_BARREIRA, OBS_CARRO };

struct Obstaculo
{
    TipoObstaculo tipo;
    glm::vec3     pos;
    float         vel_z;    // carros lentos: velocidade "de cruzeiro" (sentido -z)
    float         vel_atual; // carros lentos: velocidade agora (freiam atrás de outros)
    float         x_alvo;   // carros lentos: centro da faixa para onde estão indo
    float         giro;     // carros lentos: ângulo das rodas
    float         fase;     // carros: 1 = parado (lanternas de freio acesas)
    glm::vec3     cor;      // carros
    // Física depois da batida (corpo rígido simplificado). Enquanto
    // "atingido" é false, o obstáculo fica parado (ou anda, se for carro).
    bool          atingido;
    glm::vec3     vel;       // velocidade linear (m/s)
    glm::vec3     vel_ang;   // velocidade angular (eixo * rad/s, no mundo)
    glm::mat4     rotacao;   // orientação, em torno do centro da caixa
    bool          no_chao;   // encostou no chão neste passo da simulação
    // Tombamento: ponto de apoio (no mundo) em torno do qual o objeto está
    // girando, para ele girar sem escorregar (veja Tombamento)
    bool          tem_pivo;
    glm::vec3     pivo;
};

struct Moeda
{
    glm::vec3 pos;
    bool      coletada;
    float     t_coleta; // segundos desde a coleta (animação de "sumir")
};

static bool  g_Ativa = false;
static Fase  g_Fase;
static float g_TempoFase;    // segundos desde o início da fase atual
static float g_TempoTotal;   // segundos desde o início do evento
static float g_TempoCorrida; // segundos de corrida (sem a contagem)

// Carro do jogador
static glm::vec3 g_PosCarro;
static float     g_Vel;        // m/s, no sentido -z
static float     g_VelLateral; // m/s, no eixo x
static float     g_GiroRodas;
static bool      g_Freando;

static int   g_Vidas, g_Moedas, g_Batidas;
static float g_Invulneravel; // segundos sem levar dano depois de uma batida
static float g_Tremor;       // intensidade do tremor da câmera (batida)
static float g_ProximaLinha; // z da próxima linha de obstáculos a ser gerada

static std::vector<Obstaculo> g_Obstaculos;
static std::vector<Moeda>     g_ListaMoedas;

static unsigned g_Semente = 12345u;
static int      g_Recorde = 0;
static bool     g_NovoRecorde;
static float    g_Recompensa;      // Diversão ganha
static float    g_RecompensaHumor; // bônus de humor ganho
static int      g_MotivoFim; // 0 = tempo, 1 = bateu demais, 2 = abandonou

// --- Variações do evento -----------------------------------------------------
// Cada corrida acontece em um cenário: a hora do relógio da casa decide se é
// de noite ou no entardecer; de dia, o clima é sorteado. Durante a contagem
// regressiva, as teclas 1 a 6 trocam o cenário. Os mais difíceis pagam um
// bônus sobre as moedas coletadas.
enum Variacao { VAR_TARDE, VAR_ENTARDECER, VAR_NOITE, VAR_CHUVA, VAR_NEBLINA, VAR_RUSH, NUM_VARIACOES };

struct InfoVariacao
{
    const char* nome;
    const char* descricao; // sem acentos (a fonte não tem)
    glm::vec3   ceu;       // cor do céu e da neblina (sRGB)
    glm::vec3   dir_sol;   // sentido do chão para o sol (ou a lua)
    glm::vec3   cor_sol;
    glm::vec3   ambiente;
    float       neblina;   // densidade da neblina
    float       aderencia; // quão rápido o carro responde ao volante
    float       trafego;   // chance de uma linha virar trânsito lento
    float       bonus;     // fração extra sobre as moedas coletadas
    bool        noite;     // faróis, postes e janelas acesos
    bool        chuva;
};

static const InfoVariacao VARIACOES[NUM_VARIACOES] = {
    { "Tarde de sol", "Dia claro, pista seca.",
      glm::vec3(0.60f, 0.78f, 0.95f), glm::vec3(-0.45f, 0.80f, -0.40f), glm::vec3(1.0f, 0.95f, 0.85f),
      glm::vec3(0.28f, 0.30f, 0.34f), 0.0085f, 10.0f, 0.0f, 0.0f, false, false },
    { "Entardecer", "O sol baixo bate de frente e ofusca.",
      glm::vec3(0.96f, 0.62f, 0.42f), glm::vec3(-0.25f, 0.18f, -1.0f), glm::vec3(1.0f, 0.62f, 0.36f),
      glm::vec3(0.26f, 0.20f, 0.22f), 0.0100f, 10.0f, 0.0f, 0.10f, false, false },
    { "Noite", "So os farois e os postes iluminam a pista.",
      glm::vec3(0.03f, 0.04f, 0.09f), glm::vec3(0.30f, 1.00f, 0.40f), glm::vec3(0.06f, 0.07f, 0.14f),
      glm::vec3(0.03f, 0.04f, 0.07f), 0.0120f, 10.0f, 0.0f, 0.30f, true, false },
    { "Chuva", "Pista molhada: o carro escorrega nas curvas.",
      glm::vec3(0.44f, 0.47f, 0.52f), glm::vec3(-0.30f, 0.90f, -0.30f), glm::vec3(0.40f, 0.42f, 0.47f),
      glm::vec3(0.30f, 0.31f, 0.35f), 0.0160f, 3.0f, 0.0f, 0.30f, false, true },
    { "Neblina", "Da para ver so uns 30 metros a frente.",
      glm::vec3(0.76f, 0.78f, 0.81f), glm::vec3(-0.30f, 0.90f, -0.30f), glm::vec3(0.50f, 0.50f, 0.52f),
      glm::vec3(0.46f, 0.47f, 0.50f), 0.0330f, 10.0f, 0.0f, 0.25f, false, false },
    { "Hora do rush", "Transito pesado: carros lentos em varias faixas.",
      glm::vec3(0.62f, 0.76f, 0.90f), glm::vec3(-0.45f, 0.80f, -0.40f), glm::vec3(1.0f, 0.93f, 0.82f),
      glm::vec3(0.28f, 0.30f, 0.34f), 0.0090f, 10.0f, 0.45f, 0.20f, false, false },
};

static int g_Variacao        = VAR_TARDE;
static int g_UltimaVariacao  = -1;
static int g_BonusMoedas     = 0;    // moedas extras do cenário (no fim)

static const InfoVariacao& V() { return VARIACOES[g_Variacao]; }

// --- Destroços empurrados pelo carro ------------------------------------------
// Empurrar coisas pelo asfalto custa força: cada objeto arrastado resiste
// com o atrito dele (mu * m * g). O motor tem potência limitada (P = F * v),
// então quanto maior a resistência, menor a velocidade possível. E os pneus
// só conseguem empurrar até o limite da aderência deles: acima disso as rodas
// patinam e o carro para.
static const float POTENCIA_MOTOR = 60000.0f; // W
static const float TRACAO_MAXIMA  = 17500.0f; // N (~ 0.9 * massa * g)
static float g_Carga       = 0.0f; // força de atrito dos destroços empurrados (N), suavizada
static float g_MassaCarga  = 0.0f; // massa empurrada (kg), suavizada
static int   g_Empurrados  = 0;    // quantos objetos estão na frente do carro

static std::string g_Mensagem;
static float       g_TempoMensagem = 0.0f;

// Câmera
static glm::vec3 g_CamPos, g_CamAlvo;

// ---------------------------------------------------------------------------
// Números aleatórios

static float Aleatorio() // [0, 1)
{
    g_Semente = g_Semente * 1664525u + 1013904223u;
    return (g_Semente >> 8) / 16777216.0f;
}

static int AleatorioInt(int n) // 0 .. n-1
{
    return std::min(n - 1, (int)(Aleatorio() * n));
}

// Hash determinístico: o mesmo bloco da estrada sempre tem o mesmo cenário
static float Hash(int k, int sal)
{
    unsigned h = (unsigned)k * 374761393u + (unsigned)sal * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xFFFFFFu) / 16777216.0f;
}

// ---------------------------------------------------------------------------
// Auxiliares de desenho

// Cor (sRGB) usada pelos materiais com base_color (MAT_LATARIA, MAT_PINTURA,
// MAT_VIDRO e os texturizados da corrida, que multiplicam a cor pela textura,
// como MAT_PLASTICO e MAT_ACO). O shader faz a
// correção gamma no final, então convertemos para o espaço linear.
static void Cor(glm::vec3 c)
{
    glm::vec3 l = glm::pow(c, glm::vec3(2.2f));
    glUniform3f(g_base_color_uniform, l.r, l.g, l.b);
}

// Peças que emitem luz própria (faróis, lanternas): material MAT_UI com a
// cor no uniform "highlight".
static void Brilho(glm::vec3 c)
{
    glm::vec3 l = glm::pow(c, glm::vec3(2.2f));
    glUniform4f(g_highlight_uniform, l.r, l.g, l.b, 1.0f);
}

static void SemBrilho()
{
    glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
}

static void Caixa(const glm::mat4& M, int material, glm::vec3 a, glm::vec3 b)
{
    Cena_DesenharCaixa(M, material, glm::min(a, b), glm::max(a, b));
}

static float Suave(float t)
{
    t = std::max(0.0f, std::min(1.0f, t));
    return t * t * (3.0f - 2.0f * t);
}

// ---------------------------------------------------------------------------
// Carro (modelo hierárquico): carroceria -> rodas (esterçam e giram) -> calotas

void Corrida_DesenharCarro(const glm::mat4& M, glm::vec3 cor, float giro_rodas, float volante, bool freio, int seta)
{
    // Carroceria
    Cor(cor);
    Caixa(M, MAT_LATARIA, glm::vec3(-0.90f, 0.42f, -2.00f), glm::vec3(0.90f, 0.86f,  2.00f)); // corpo
    Caixa(M, MAT_LATARIA, glm::vec3(-0.82f, 1.36f, -1.10f), glm::vec3(0.82f, 1.45f,  0.62f)); // teto
    for (int sx = -1; sx <= 1; sx += 2) // colunas do teto
    {
        Caixa(M, MAT_LATARIA, glm::vec3(sx * 0.78f, 0.86f,  0.58f), glm::vec3(sx * 0.83f, 1.40f,  0.70f));
        Caixa(M, MAT_LATARIA, glm::vec3(sx * 0.78f, 0.86f, -1.15f), glm::vec3(sx * 0.83f, 1.40f, -1.03f));
    }

    // Vidros (escuros, lisos e bem brilhantes)
    Cor(glm::vec3(0.10f, 0.13f, 0.18f));
    Caixa(M, MAT_VIDRO, glm::vec3(-0.80f, 0.86f, -1.12f), glm::vec3(0.80f, 1.36f, 0.68f));

    // Saia entre as rodas, para-choques e grade (plástico preto texturizado)
    Cor(glm::vec3(0.16f, 0.16f, 0.18f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.86f, 0.24f, -0.90f), glm::vec3(0.86f, 0.42f,  0.90f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.92f, 0.26f,  1.94f), glm::vec3(0.92f, 0.48f,  2.08f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.92f, 0.26f, -2.08f), glm::vec3(0.92f, 0.48f, -1.94f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.45f, 0.52f,  2.00f), glm::vec3(0.45f, 0.70f,  2.02f));

    // Faróis e lanternas (brilho próprio)
    Brilho(glm::vec3(1.0f, 0.97f, 0.85f));
    Caixa(M, MAT_UI, glm::vec3( 0.52f, 0.60f, 2.00f), glm::vec3( 0.84f, 0.74f, 2.03f));
    Caixa(M, MAT_UI, glm::vec3(-0.84f, 0.60f, 2.00f), glm::vec3(-0.52f, 0.74f, 2.03f));
    Brilho(freio ? glm::vec3(1.0f, 0.12f, 0.08f) : glm::vec3(0.50f, 0.04f, 0.04f));
    Caixa(M, MAT_UI, glm::vec3( 0.55f, 0.62f, -2.03f), glm::vec3( 0.86f, 0.76f, -2.00f));
    Caixa(M, MAT_UI, glm::vec3(-0.86f, 0.62f, -2.03f), glm::vec3(-0.55f, 0.76f, -2.00f));
    // Setas (pisca-pisca âmbar nos cantos de trás e da frente), piscando
    // 1.5 vezes por segundo
    if (seta != 0 && std::fmod(g_TempoTotal, 0.66f) < 0.33f)
    {
        Brilho(glm::vec3(1.0f, 0.62f, 0.05f));
        float x0 = seta * 0.78f, x1 = seta * 0.92f;
        Caixa(M, MAT_UI, glm::vec3(std::min(x0, x1), 0.78f, -2.04f), glm::vec3(std::max(x0, x1), 0.86f, -1.98f));
        Caixa(M, MAT_UI, glm::vec3(std::min(x0, x1), 0.60f,  1.98f), glm::vec3(std::max(x0, x1), 0.68f,  2.04f));
    }
    SemBrilho();

    // Rodas: cada uma é posicionada relativa à carroceria; as dianteiras
    // (z > 0) esterçam em torno de Y e todas giram em torno do eixo X.
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
        {
            glm::mat4 R = M * Matrix_Translate(sx * 0.86f, RAIO_RODA, sz * 1.30f);
            if (sz > 0)
                R = R * Matrix_Rotate_Y(volante);
            R = R * Matrix_Rotate_X(giro_rodas);

            Cor(glm::vec3(0.09f, 0.09f, 0.09f)); // pneu (borracha)
            Cena_DesenharObjeto("the_sphere", R * Matrix_Scale(0.14f, RAIO_RODA, RAIO_RODA), MAT_PNEU);

            // Calota: uma cruz metálica na face de fora, que deixa ver o giro
            float x0 = sx * 0.125f, x1 = sx * 0.150f;
            Caixa(R, MAT_METAL, glm::vec3(x0, -0.22f, -0.04f), glm::vec3(x1, 0.22f, 0.04f));
            Caixa(R, MAT_METAL, glm::vec3(x0, -0.04f, -0.22f), glm::vec3(x1, 0.04f, 0.22f));
        }
}

// ---------------------------------------------------------------------------
// Obstáculos e moedas

// Caixa de colisão de cada obstáculo, relativa à sua posição. Um pouco menor
// que o desenho, para que "raspar" não conte como batida.
static AABB CaixaLocal(TipoObstaculo t)
{
    switch (t)
    {
        case OBS_CONE:     return { glm::vec3(-0.25f, 0.0f, -0.25f), glm::vec3(0.25f, 0.80f, 0.25f) };
        case OBS_CAIXAS:   return { glm::vec3(-0.62f, 0.0f, -0.62f), glm::vec3(0.62f, 1.75f, 0.62f) };
        case OBS_BARREIRA: return { glm::vec3(-1.15f, 0.0f, -0.15f), glm::vec3(1.15f, 1.10f, 0.15f) };
        case OBS_CARRO:    return { glm::vec3(-0.88f, 0.0f, -2.00f), glm::vec3(0.88f, 1.45f, 2.00f) };
    }
    return { glm::vec3(-0.5f), glm::vec3(0.5f) };
}

// Massa de cada obstáculo (kg): define quem empurra quem nas colisões
static float Massa(TipoObstaculo t)
{
    switch (t)
    {
        case OBS_CONE:     return 6.0f;
        case OBS_CAIXAS:   return 60.0f;
        case OBS_BARREIRA: return 25.0f;
        case OBS_CARRO:    return 1100.0f;
    }
    return 50.0f;
}

static const float MASSA_JOGADOR = 1300.0f;
static const float GRAVIDADE     = 15.0f; // um pouco maior que 9.8: fica mais "arcade"
static const float RESTITUICAO   = 0.3f;  // quanto da velocidade sobra depois de um choque

// Coeficiente de atrito (Coulomb) de cada obstáculo com o asfalto e com os
// outros objetos: deslizando, a desaceleração é mu * g.
static float Atrito(TipoObstaculo t)
{
    switch (t)
    {
        case OBS_CONE:     return 0.6f; // plástico
        case OBS_CAIXAS:   return 0.8f; // madeira
        case OBS_BARREIRA: return 0.8f; // madeira e aço
        case OBS_CARRO:    return 1.0f; // lataria raspando no asfalto
    }
    return 0.8f;
}

static glm::vec3 CentroLocal(TipoObstaculo t)
{
    AABB l = CaixaLocal(t);
    return (l.min + l.max) * 0.5f;
}

// Matriz de modelagem do obstáculo: gira em torno do centro da sua caixa
static glm::mat4 MatrizObstaculo(const Obstaculo& o)
{
    glm::vec3 c = CentroLocal(o.tipo);
    return Matrix_Translate(o.pos.x + c.x, o.pos.y + c.y, o.pos.z + c.z) * o.rotacao
         * Matrix_Translate(-c.x, -c.y, -c.z);
}

// Caixa alinhada aos eixos que contém a caixa local girada (8 cantos)
static AABB CaixaMundo(const Obstaculo& o)
{
    AABB l = CaixaLocal(o.tipo);
    if (!o.atingido)
        return { l.min + o.pos, l.max + o.pos };

    glm::mat4 M = MatrizObstaculo(o);
    AABB r = { glm::vec3(1e30f), glm::vec3(-1e30f) };
    for (int i = 0; i < 8; ++i)
    {
        glm::vec4 p((i & 1) ? l.max.x : l.min.x, (i & 2) ? l.max.y : l.min.y, (i & 4) ? l.max.z : l.min.z, 1.0f);
        glm::vec3 w = glm::vec3(M * p);
        r.min = glm::min(r.min, w);
        r.max = glm::max(r.max, w);
    }
    return r;
}

// Velocidade atual do obstáculo (parado, andando ou voando)
static glm::vec3 Velocidade(const Obstaculo& o)
{
    return o.atingido ? o.vel : glm::vec3(0.0f, 0.0f, -o.vel_atual);
}

// Normal de separação entre duas caixas que se sobrepõem: o eixo de menor
// penetração, apontando de B para A. "pen" recebe a profundidade.
static glm::vec3 NormalSeparacao(const AABB& a, const AABB& b, float& pen)
{
    glm::vec3 sobre = glm::min(a.max, b.max) - glm::max(a.min, b.min);
    glm::vec3 d = (a.min + a.max) * 0.5f - (b.min + b.max) * 0.5f;
    glm::vec3 n(0.0f);
    if (sobre.x <= sobre.y && sobre.x <= sobre.z) { pen = sobre.x; n.x = (d.x >= 0.0f) ? 1.0f : -1.0f; }
    else if (sobre.y <= sobre.z)                  { pen = sobre.y; n.y = (d.y >= 0.0f) ? 1.0f : -1.0f; }
    else                                          { pen = sobre.z; n.z = (d.z >= 0.0f) ? 1.0f : -1.0f; }
    return n;
}

// Obstáculo passa a ser simulado pela física (com a velocidade que já tinha)
static void Soltar(Obstaculo& o)
{
    if (o.atingido)
        return;
    o.vel      = Velocidade(o);
    o.atingido = true;
}

// Gira aleatoriamente, mais rápido para objetos leves
static void ImpulsoAngular(Obstaculo& o, float intensidade)
{
    glm::vec3 eixo(Aleatorio() - 0.5f, 0.4f * (Aleatorio() - 0.5f), Aleatorio() - 0.5f);
    if (glm::length(eixo) < 1e-3f) eixo = glm::vec3(1.0f, 0.0f, 0.0f);
    float w = intensidade * 40.0f / std::sqrt(Massa(o.tipo));
    o.vel_ang += glm::normalize(eixo) * std::min(12.0f, w);
}

static AABB CaixaCarro()
{
    return { g_PosCarro + glm::vec3(-0.80f, 0.0f, -1.90f), g_PosCarro + glm::vec3(0.80f, 1.40f, 1.90f) };
}

static float XFaixa(int faixa) // faixa 0, 1 ou 2
{
    return (faixa - 1) * LARGURA_FAIXA;
}

static void AdicionarObstaculo(TipoObstaculo tipo, float x, float z)
{
    Obstaculo o;
    o.tipo     = tipo;
    o.pos      = glm::vec3(x, 0.0f, z);
    o.vel_z    = 0.0f;
    o.vel_atual = 0.0f;
    o.x_alvo   = x;
    o.giro     = 0.0f;
    o.fase     = 0.0f;
    o.cor      = glm::vec3(1.0f);
    o.atingido = false;
    o.vel      = glm::vec3(0.0f);
    o.vel_ang  = glm::vec3(0.0f);
    o.rotacao  = Matrix_Identity();
    o.no_chao  = true;
    o.tem_pivo = false;
    o.pivo     = glm::vec3(0.0f);

    if (tipo == OBS_CARRO)
    {
        static const glm::vec3 cores[] = {
            glm::vec3(0.15f, 0.35f, 0.80f), glm::vec3(0.95f, 0.80f, 0.15f), glm::vec3(0.20f, 0.60f, 0.30f),
            glm::vec3(0.85f, 0.85f, 0.88f), glm::vec3(0.55f, 0.20f, 0.60f), glm::vec3(0.95f, 0.45f, 0.10f),
        };
        o.cor   = cores[AleatorioInt(6)];
        o.vel_z = 6.0f + 4.0f * Aleatorio();
        o.vel_atual = o.vel_z;
    }
    g_Obstaculos.push_back(o);
}

static void BloquearFaixa(int faixa, float z)
{
    float x = XFaixa(faixa);
    switch (AleatorioInt(3))
    {
        case 0: // dois cones lado a lado
            AdicionarObstaculo(OBS_CONE, x - 0.6f, z);
            AdicionarObstaculo(OBS_CONE, x + 0.6f, z);
            break;
        case 1: AdicionarObstaculo(OBS_CAIXAS, x, z);   break;
        default: AdicionarObstaculo(OBS_BARREIRA, x, z); break;
    }
}

static void FileiraMoedas(int faixa, float z, int n)
{
    for (int i = 0; i < n; ++i)
        g_ListaMoedas.push_back({ glm::vec3(XFaixa(faixa), 0.9f, z - 3.0f * i), false, 0.0f });
}

// --- Faixas reservadas pelos carros lentos ------------------------------------
// Um carro lento continua andando depois de gerado. Para ele nunca dar de
// cara com obstáculos gerados depois (mais à frente), ele "reserva" o trecho
// da faixa que vai percorrer até o jogador passar por ele. As linhas novas
// não põem obstáculos em trecho reservado.
struct Reserva
{
    int   faixa;
    float z_tras, z_frente; // z_frente < z_tras (a pista vai para -z)
};
static std::vector<Reserva> g_Reservas;

static bool FaixaReservada(int faixa, float z)
{
    for (const Reserva& r : g_Reservas)
        if (r.faixa == faixa && z <= r.z_tras + 4.0f && z >= r.z_frente - 4.0f)
            return true;
    return false;
}

static void AdicionarCarroLento(int faixa, float z, float fator_velocidade)
{
    AdicionarObstaculo(OBS_CARRO, XFaixa(faixa), z);
    Obstaculo& o = g_Obstaculos.back();
    o.vel_z    *= fator_velocidade;
    o.vel_atual = o.vel_z;

    // Quanto tempo até o jogador alcançar o carro (contando com a menor
    // velocidade de cruzeiro do jogador, 17 m/s, e o carro sumindo 25 m atrás
    // da câmera), e quanto o carro anda nesse tempo
    float distancia = std::max(0.0f, g_PosCarro.z - z) + 30.0f;
    float tempo = distancia / std::max(2.0f, 17.0f - o.vel_z) + 2.0f;
    g_Reservas.push_back({ faixa, z + 6.0f, z - o.vel_z * tempo - 10.0f });
}

// Dificuldade de 0 a 1, cresce com a distância percorrida
static float Dificuldade(float z)
{
    return std::min(1.0f, -z / 1500.0f);
}

// Gera uma "linha" de desafios na posição z. Sempre sobra pelo menos uma
// faixa livre, e nada é posto no caminho de um carro lento (faixa reservada).
static void GerarLinha(float z)
{
    float dif = Dificuldade(z);

    bool reservada[3];
    for (int f = 0; f < 3; ++f)
        reservada[f] = FaixaReservada(f, z);

    // Faixa sorteada entre as não reservadas (-1 se as três estão)
    auto sorteia_livre = [&]() {
        int opcoes[3], n = 0;
        for (int f = 0; f < 3; ++f)
            if (!reservada[f])
                opcoes[n++] = f;
        return (n > 0) ? opcoes[AleatorioInt(n)] : -1;
    };
    // Faixa que o jogador sempre terá para passar: de preferência uma sem
    // carro lento (senão ele ficaria preso atrás dele)
    auto escolhe_passagem = [&]() {
        int f = sorteia_livre();
        return (f >= 0) ? f : AleatorioInt(3);
    };

    // Hora do rush: carros lentos em duas faixas; a terceira fica livre
    if (V().trafego > 0.0f && Aleatorio() < V().trafego)
    {
        int livre = escolhe_passagem();
        for (int f = 0; f < 3; ++f)
            if (f != livre && !reservada[f])
                AdicionarCarroLento(f, z - 5.0f * Aleatorio(), 0.55f); // engarrafado: bem mais devagar
        FileiraMoedas(livre, z, 5);
        return;
    }

    int r = AleatorioInt(100);
    int f = sorteia_livre();
    if (f < 0)
        r = 0; // as três faixas têm carro passando: só moedas

    if (r < 20)
    {
        // Só moedas
        FileiraMoedas(AleatorioInt(3), z, 6);
    }
    else if (r < 48)
    {
        // Uma faixa bloqueada; moedas em outra
        BloquearFaixa(f, z);
        FileiraMoedas((f + 1 + AleatorioInt(2)) % 3, z, 4);
    }
    else if (r < 60 + (int)(15 * dif))
    {
        // Duas faixas bloqueadas (menos as reservadas): as moedas ficam na
        // faixa livre
        int livre = escolhe_passagem();
        for (int k = 0; k < 3; ++k)
            if (k != livre && !reservada[k])
                BloquearFaixa(k, z);
        FileiraMoedas(livre, z + 6.0f, 3);
    }
    else
    {
        // Carro lento em uma faixa
        AdicionarCarroLento(f, z, 1.0f);
        FileiraMoedas((f + 1 + AleatorioInt(2)) % 3, z, 5);
    }
}

static void AtualizarCamera(float dt);

// ---------------------------------------------------------------------------
// Início, fim e teclas

// Cenário da corrida: de noite no relógio da casa, a corrida é de noite; no
// fim da tarde, no entardecer. De dia, o clima é sorteado (sem repetir o
// anterior).
static int EscolherVariacao()
{
    int h = Relogio_Hora();
    if (h >= 19 || h < 5)
        return VAR_NOITE;
    if (h >= 17)
        return VAR_ENTARDECER;
    static const int DIA[] = { VAR_TARDE, VAR_TARDE, VAR_CHUVA, VAR_NEBLINA, VAR_RUSH };
    int v = VAR_TARDE;
    for (int tentativa = 0; tentativa < 5; ++tentativa)
    {
        v = DIA[AleatorioInt(5)];
        if (v != g_UltimaVariacao)
            break;
    }
    return v;
}

// Pista do começo: moedas logo à frente e o resto gerado conforme o carro anda
static void PrepararPista()
{
    g_Obstaculos.clear();
    g_ListaMoedas.clear();
    g_Reservas.clear();
    FileiraMoedas(1, -25.0f, 5);
    g_ProximaLinha = -70.0f;
}

bool Corrida_Ativa()
{
    return g_Ativa;
}

void Corrida_Iniciar()
{
    g_Ativa        = true;
    g_Fase         = FASE_CONTAGEM;
    g_TempoFase    = 0.0f;
    g_TempoTotal   = 0.0f;
    g_TempoCorrida = 0.0f;

    g_PosCarro     = glm::vec3(0.0f);
    g_Vel          = 0.0f;
    g_VelLateral   = 0.0f;
    g_GiroRodas    = 0.0f;
    g_Freando      = true;

    g_Vidas        = VIDAS;
    g_Moedas       = 0;
    g_Batidas      = 0;
    g_Invulneravel = 0.0f;
    g_Tremor       = 0.0f;
    g_NovoRecorde  = false;
    g_Recompensa   = 0.0f;
    g_RecompensaHumor = 0.0f;
    g_MotivoFim    = 0;
    g_TempoMensagem = 0.0f;

    g_Semente = 12345u + (unsigned)(glfwGetTime() * 1000.0);
    g_Variacao = EscolherVariacao();
    g_UltimaVariacao = g_Variacao;
    g_BonusMoedas = 0;
    g_Carga = g_MassaCarga = 0.0f;
    g_Empurrados = 0;
    PrepararPista();

    // Posição inicial da câmera (início da curva de Bézier da apresentação)
    AtualizarCamera(0.0f);
}

static void Terminar(int motivo)
{
    if (g_Fase == FASE_FIM)
        return;
    g_Fase      = FASE_FIM;
    g_TempoFase = 0.0f;
    g_MotivoFim = motivo;

    // Recompensa: o passeio sempre melhora a Diversão e o Humor do
    // personagem; as moedas aumentam o ganho
    g_Recompensa      = std::min(0.6f, 0.15f + 0.012f * g_Moedas);
    g_RecompensaHumor = std::min(0.3f, 0.10f + 0.005f * g_Moedas);
    Necessidades_Alterar(DIVERSAO, g_Recompensa);
    Necessidades_BonusHumor(g_RecompensaHumor);

    // As moedas coletadas vão para a carteira (gastas na loja de móveis)
    // e contam para as missões
    // Os cenários difíceis pagam um bônus sobre as moedas coletadas
    g_BonusMoedas = (int)std::round(g_Moedas * V().bonus);
    Loja_Ganhar(g_Moedas + g_BonusMoedas);
    Missoes_EventoCorrida(g_Moedas);

    if (g_Moedas > g_Recorde)
    {
        g_Recorde     = g_Moedas;
        g_NovoRecorde = true;
    }
}

void Corrida_Tecla(int key)
{
    if (!g_Ativa)
        return;

    if (g_Fase == FASE_FIM)
    {
        // Volta para casa (espera um pouco, para não pular a tela sem querer)
        bool confirmar = (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER ||
                          key == GLFW_KEY_SPACE || key == GLFW_KEY_ESCAPE);
        if (confirmar && g_TempoFase > 0.8f)
            g_Ativa = false;
    }
    else if (key == GLFW_KEY_ESCAPE)
        Terminar(2);
    else if (g_Fase == FASE_CONTAGEM && key >= GLFW_KEY_1 && key < GLFW_KEY_1 + NUM_VARIACOES)
    {
        // Troca o cenário antes da largada (a pista é gerada de novo, pois o
        // trânsito depende do cenário)
        g_Variacao = key - GLFW_KEY_1;
        g_UltimaVariacao = g_Variacao;
        PrepararPista();
    }
}

// ---------------------------------------------------------------------------
// Atualização (tudo baseado em delta t)

static glm::vec3 PosicaoPerseguicao()
{
    // Atrás e acima do carro; afasta um pouco quando a velocidade aumenta
    return glm::vec3(0.7f * g_PosCarro.x, 2.7f, g_PosCarro.z + 6.8f + 0.04f * g_Vel);
}

static glm::vec3 AlvoPerseguicao()
{
    return glm::vec3(0.85f * g_PosCarro.x, 1.0f, g_PosCarro.z - 6.0f);
}

// Curva de Bézier cúbica: B(t) = (1-t)^3 P0 + 3(1-t)^2 t P1 + 3(1-t) t^2 P2 + t^3 P3
static glm::vec3 Bezier(glm::vec3 p0, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3, float t)
{
    float u = 1.0f - t;
    return (u * u * u) * p0 + (3.0f * u * u * t) * p1 + (3.0f * u * t * t) * p2 + (t * t * t) * p3;
}

static void AtualizarCamera(float dt)
{
    if (g_Fase == FASE_CONTAGEM)
    {
        // Apresentação: a câmera sai da frente do carro, contorna ele pelo
        // lado e termina atrás dele, percorrendo uma curva de Bézier cúbica.
        float t = Suave(g_TempoFase / (TEMPO_CONTAGEM - 0.4f));
        glm::vec3 c = g_PosCarro;
        g_CamPos  = Bezier(c + glm::vec3(6.0f, 7.0f, -15.0f),
                           c + glm::vec3(14.0f, 4.0f, -3.0f),
                           c + glm::vec3(7.0f, 3.0f, 10.0f),
                           PosicaoPerseguicao(), t);
        g_CamAlvo = glm::mix(c + glm::vec3(0.0f, 0.8f, 0.0f), AlvoPerseguicao(), t);
        return;
    }

    // Perseguição: segue o carro; no eixo x com atraso (suavização com dt),
    // o que dá a sensação das curvas ao mudar de faixa
    glm::vec3 pos  = PosicaoPerseguicao();
    glm::vec3 alvo = AlvoPerseguicao();
    float k = std::min(1.0f, 4.0f * dt);
    g_CamPos.x  += (pos.x - g_CamPos.x) * k;
    g_CamPos.y   = pos.y;
    g_CamPos.z   = pos.z;
    g_CamAlvo.x += (alvo.x - g_CamAlvo.x) * k;
    g_CamAlvo.y  = alvo.y;
    g_CamAlvo.z  = alvo.z;
}

// --- Física dos obstáculos arremessados --------------------------------------
// Corpo rígido simplificado, integrado com passos pequenos (estável mesmo com
// dt grande):
//   1) gravidade e integração de posição e orientação (Euler);
//   2) chão (y = 0): o ponto mais baixo da caixa girada não pode ficar abaixo
//      dele; a velocidade vertical é refletida com perda (quique), há atrito
//      ao deslizar e, quase parado, o objeto "assenta" sobre a face mais
//      próxima de ficar para baixo;
//   3) obstáculo x obstáculo (AABB x AABB): separa as caixas pelo eixo de
//      menor penetração e troca impulso conforme as massas. Um objeto parado
//      que leva um impulso forte também é derrubado (reação em cadeia);
//   4) carro do jogador x destroços: o carro (massa "infinita") empurra o que
//      estiver na frente, sem tirar vida.

static void ResolverContatos()
{
    // 4) carro do jogador x destroços. Vem primeiro: o carro tem massa
    //    "infinita", então quem encosta nele fica "preso" a ele (também
    //    massa infinita) nos contatos com os outros objetos abaixo. Assim um
    //    destroço imprensado entre o carro e outro objeto empurra esse outro
    //    objeto, em vez de ser empurrado de volta para dentro dele.
    AABB carro = CaixaCarro();
    glm::vec3 vel_carro(g_VelLateral, 0.0f, -g_Vel);
    std::vector<char> preso(g_Obstaculos.size(), 0);
    for (size_t i = 0; i < g_Obstaculos.size(); ++i)
    {
        Obstaculo& o = g_Obstaculos[i];
        if (!o.atingido)
            continue;
        AABB c = CaixaMundo(o);
        if (!Intersecao_AABB_AABB(c, carro))
            continue;
        float pen;
        glm::vec3 n = NormalSeparacao(c, carro, pen);
        o.pos += n * pen; // a posição do carro não muda (é controlada pelo jogador)

        // Impulso trocado pelos dois: um destroço pesado freia o carro do
        // jogador; um cone quase não faz diferença
        float vn = glm::dot(o.vel - vel_carro, n);
        if (vn < 0.0f)
        {
            float imp = -(1.0f + RESTITUICAO) * vn / (1.0f / Massa(o.tipo) + 1.0f / MASSA_JOGADOR);
            o.vel += n * (imp / Massa(o.tipo));
            glm::vec3 dv = -n * (imp / MASSA_JOGADOR); // variação da velocidade do carro
            g_Vel        = std::max(0.0f, g_Vel - dv.z); // g_Vel é no sentido -z
            g_VelLateral += dv.x;
            vel_carro = glm::vec3(g_VelLateral, 0.0f, -g_Vel);
        }
        preso[i] = 1;
    }

    // 3) obstáculo x obstáculo
    for (size_t i = 0; i < g_Obstaculos.size(); ++i)
    {
        if (!g_Obstaculos[i].atingido)
            continue;
        for (size_t j = 0; j < g_Obstaculos.size(); ++j)
        {
            if (j == i || (g_Obstaculos[j].atingido && j < i)) // cada par uma vez
                continue;
            Obstaculo& a = g_Obstaculos[i];
            Obstaculo& b = g_Obstaculos[j];

            AABB ca = CaixaMundo(a), cb = CaixaMundo(b);
            if (!Intersecao_AABB_AABB(ca, cb))
                continue;

            float pen;
            glm::vec3 n = NormalSeparacao(ca, cb, pen); // de b para a

            // Inverso das massas (0 = massa infinita)
            float inv_a = preso[i] ? 0.0f : 1.0f / Massa(a.tipo);
            float inv_b = preso[j] ? 0.0f : 1.0f / Massa(b.tipo);
            if (inv_a + inv_b <= 0.0f)
                continue; // os dois presos ao carro: andam juntos

            // Impulso: j = -(1 + e) * vn / (1/ma + 1/mb), com vn = velocidade
            // relativa na direção da normal (só se estão se aproximando)
            float vn = glm::dot(Velocidade(a) - Velocidade(b), n);
            float imp = (vn < 0.0f) ? -(1.0f + RESTITUICAO) * vn / (inv_a + inv_b) : 0.0f;

            // Um obstáculo parado só é derrubado se o choque for forte (ou se
            // está sendo empurrado pelo carro do jogador); senão ele funciona
            // como uma parede (massa infinita)
            if (!b.atingido)
            {
                if (imp * inv_b > 1.5f || inv_a == 0.0f)
                {
                    Soltar(b);
                    ImpulsoAngular(b, imp * inv_b * 0.3f);
                }
                else
                {
                    inv_b = 0.0f;
                    imp = (vn < 0.0f) ? -(1.0f + RESTITUICAO) * vn / inv_a : 0.0f;
                }
            }

            // Separa as caixas proporcionalmente ao inverso das massas
            float soma = inv_a + inv_b;
            a.pos += n * (pen * inv_a / soma);
            b.pos -= n * (pen * inv_b / soma);

            a.vel += n * (imp * inv_a);
            if (b.atingido)
                b.vel -= n * (imp * inv_b);

            // Atrito entre os dois (Coulomb): impulso tangencial que freia o
            // deslizamento relativo, limitado a mu * impulso normal. É o que
            // faz um objeto parar em cima de outro em vez de escorregar.
            if (imp > 0.0f)
            {
                glm::vec3 vr = Velocidade(a) - Velocidade(b);
                glm::vec3 vt = vr - n * glm::dot(vr, n);
                float st = glm::length(vt);
                if (st > 1e-5f)
                {
                    float mu = 0.5f * (Atrito(a.tipo) + Atrito(b.tipo));
                    float jt = std::min(st / (inv_a + inv_b), mu * imp);
                    glm::vec3 t = vt / st;
                    a.vel -= t * (jt * inv_a);
                    if (b.atingido)
                        b.vel += t * (jt * inv_b);
                }
            }
        }
    }
}

// Meias-dimensões e centro da caixa local
static glm::vec3 MeiaCaixa(TipoObstaculo t)
{
    AABB l = CaixaLocal(t);
    return (l.max - l.min) * 0.5f;
}

// Ponto do segmento [a, b] mais próximo de p (no plano XZ)
static glm::vec2 MaisProximoSegmento(glm::vec2 p, glm::vec2 a, glm::vec2 b)
{
    glm::vec2 ab = b - a;
    float l2 = glm::dot(ab, ab);
    float t = (l2 > 1e-8f) ? glm::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
    return a + t * ab;
}

// Tombamento pela gravidade, para um objeto encostado no chão. Retorna true
// se ele está tombando (ainda não está apoiado de forma estável).
//
//  - Base de apoio: cantos da caixa que tocam o chão (1 = canto, 2 = aresta,
//    4 = face). Se o centro de massa não está em cima da base, a gravidade
//    faz um torque em torno do ponto de apoio mais próximo:
//        torque = r x (m g),  I ~ (4/3) m |r|^2  (caixa girando na aresta)
//        aceleração angular = torque / I
//    e o objeto gira em torno desse ponto (sem escorregar, veja PassoFisica).
//  - Pose "esbelta": apoiado em uma face pequena com o centro de massa alto
//    (ex: carro de ponta, barreira em pé na ponta, cone de cabeça para
//    baixo). Na realidade qualquer tranco derruba: ele tomba em torno da
//    aresta da base, na direção em que volta para a posição normal. A pose
//    normal (em pé) é sempre estável.
static bool Tombamento(Obstaculo& o, float h)
{
    const glm::vec3 cima(0.0f, 1.0f, 0.0f);
    glm::mat4 M = MatrizObstaculo(o);
    AABB l = CaixaLocal(o.tipo);

    glm::vec3 cantos[8];
    float ymin = 1e30f;
    for (int i = 0; i < 8; ++i)
    {
        glm::vec4 c((i & 1) ? l.max.x : l.min.x, (i & 2) ? l.max.y : l.min.y, (i & 4) ? l.max.z : l.min.z, 1.0f);
        cantos[i] = glm::vec3(M * c);
        ymin = std::min(ymin, cantos[i].y);
    }
    std::vector<glm::vec2> apoio;
    for (const glm::vec3& c : cantos)
        if (c.y < ymin + 0.03f)
            apoio.push_back(glm::vec2(c.x, c.z));

    glm::vec3 cm = glm::vec3(M * glm::vec4(CentroLocal(o.tipo), 1.0f)); // centro de massa
    glm::vec2 cm2(cm.x, cm.z);

    // Ordena os pontos da base em volta do centróide (polígono convexo)
    glm::vec2 centroide(0.0f);
    for (const glm::vec2& p : apoio) centroide += p;
    centroide /= (float)apoio.size();
    std::sort(apoio.begin(), apoio.end(), [&](const glm::vec2& a, const glm::vec2& b) {
        return std::atan2(a.y - centroide.y, a.x - centroide.x) < std::atan2(b.y - centroide.y, b.x - centroide.x);
    });

    // Qual eixo local está mais na vertical, e se essa pose é "esbelta"
    int k = 0; float sinal = 1.0f, maior = -1.0f;
    for (int i = 0; i < 3; ++i)
    {
        float d = glm::dot(glm::vec3(o.rotacao[i]), cima);
        if (std::fabs(d) > maior) { maior = std::fabs(d); k = i; sinal = (d >= 0.0f) ? 1.0f : -1.0f; }
    }
    glm::vec3 e = MeiaCaixa(o.tipo);
    float largura = std::min(e[(k + 1) % 3], e[(k + 2) % 3]);
    bool pose_normal = (k == 1 && sinal > 0.0f);
    bool esbelta = !pose_normal && e[k] > 1.5f * largura;

    // Direção em que o objeto volta para a posição normal: a que leva o
    // eixo y local ("em pé") para cima; de cabeça para baixo, o eixo x
    glm::vec3 y_local = glm::vec3(o.rotacao[1]);
    glm::vec3 dir = -(y_local - cima * glm::dot(y_local, cima));
    if (glm::length(dir) < 0.1f)
    {
        glm::vec3 x_local = glm::vec3(o.rotacao[0]);
        dir = x_local - cima * glm::dot(x_local, cima);
    }
    dir = (glm::length(dir) > 1e-3f) ? glm::normalize(dir) : glm::vec3(1.0f, 0.0f, 0.0f);
    glm::vec2 dir2(dir.x, dir.z);

    if (esbelta)
    {
        // Pose esbelta (ex: carro de ponta): tomba na direção "dir", girando
        // em torno da aresta da base que fica desse lado, com o torque que
        // a gravidade faz quando o centro de massa passa da aresta:
        //   aceleração = m g * largura / I,  I = (4/3) m (altura^2 + largura^2)
        // Quando ele passa de 45 graus, o eixo vertical muda e a pose deixa
        // de ser esbelta: daí em diante vale o torque normal (abaixo).
        float ext = -1e30f;
        for (const glm::vec2& p : apoio) ext = std::max(ext, glm::dot(p - cm2, dir2));
        glm::vec2 soma(0.0f); int n = 0;
        for (const glm::vec2& p : apoio)
            if (glm::dot(p - cm2, dir2) > ext - 0.03f) { soma += p; ++n; }
        glm::vec2 p2 = soma / (float)n;
        float acel = GRAVIDADE * largura / ((4.0f / 3.0f) * (e[k] * e[k] + largura * largura));
        o.vel_ang += glm::cross(cima, dir) * (acel * h);
        o.tem_pivo = true;
        o.pivo = glm::vec3(p2.x, ymin, p2.y);
        return true;
    }

    // Centro de massa dentro da base? Senão, ponto de apoio mais próximo dele
    bool dentro = apoio.size() >= 3;
    glm::vec2 pivo2 = apoio[0];
    float melhor = 1e30f;
    for (size_t i = 0; i < apoio.size(); ++i)
    {
        glm::vec2 a = apoio[i], b = apoio[(i + 1) % apoio.size()];
        if (apoio.size() >= 3)
        {
            glm::vec2 ab = b - a, ap = cm2 - a;
            if (ab.x * ap.y - ab.y * ap.x < -1e-4f) // à direita de uma aresta (sentido anti-horário)
                dentro = false;
        }
        glm::vec2 q = MaisProximoSegmento(cm2, a, b);
        float d = glm::length(q - cm2);
        if (d < melhor) { melhor = d; pivo2 = q; }
    }

    if (!dentro && melhor > 0.005f)
    {
        // Torque da gravidade em torno do ponto de apoio
        glm::vec3 pivo(pivo2.x, ymin, pivo2.y);
        glm::vec3 r = cm - pivo;
        glm::vec3 alfa = glm::cross(r, glm::vec3(0.0f, -GRAVIDADE, 0.0f)) / ((4.0f / 3.0f) * glm::dot(r, r));
        o.vel_ang += alfa * h;
        o.tem_pivo = true;
        o.pivo = pivo;
        return true;
    }

    if (!dentro)
    {
        // Equilibrado exatamente em cima de uma aresta ou canto: um empurrão
        // pequeno decide o lado, e a gravidade faz o resto
        o.vel_ang += glm::cross(cima, dir) * (4.0f * h);
        return true;
    }

    o.tem_pivo = false;
    return false; // estável
}

static void PassoFisica(float h)
{
    // 1) e 2): movimento e chão
    for (Obstaculo& o : g_Obstaculos)
    {
        if (!o.atingido)
            continue;

        o.vel.y -= GRAVIDADE * h;
        o.pos   += o.vel * h;

        float w = glm::length(o.vel_ang);
        if (w > 1e-4f)
        {
            // Tombando no chão: gira em torno do ponto de apoio (e não do
            // centro), para a quina que está no chão não escorregar
            glm::vec3 pivo_local(0.0f);
            bool travar = o.tem_pivo && glm::length(glm::vec2(o.vel.x, o.vel.z)) < 1.0f;
            if (travar)
                pivo_local = glm::vec3(glm::inverse(MatrizObstaculo(o)) * glm::vec4(o.pivo, 1.0f));
            o.rotacao = Matrix_Rotate(w * h, glm::vec4(o.vel_ang / w, 0.0f)) * o.rotacao;
            if (travar)
                o.pos += o.pivo - glm::vec3(MatrizObstaculo(o) * glm::vec4(pivo_local, 1.0f));
        }
        o.tem_pivo = false;

        o.no_chao = false;
        AABB c = CaixaMundo(o);
        if (c.min.y < 0.0f)
        {
            o.pos.y  -= c.min.y; // tira de dentro do chão
            o.no_chao = true;

            if (o.vel.y < 0.0f)
            {
                float impacto = -o.vel.y;
                o.vel.y = (impacto > 2.0f) ? impacto * RESTITUICAO : 0.0f; // quica ou para
                // Só uma batida de verdade freia o giro (apoiado, a gravidade
                // deixa vel.y um pouco negativa a cada passo, e frear sempre
                // impediria o objeto de tombar)
                if (impacto > 2.0f)
                    o.vel_ang *= 0.75f;
            }

            // Atrito de Coulomb: desacelera o deslizamento horizontal (mu * g)
            // até parar
            glm::vec2 vh(o.vel.x, o.vel.z);
            float v = glm::length(vh);
            float freio = Atrito(o.tipo) * GRAVIDADE * h;
            vh = (v > freio) ? vh * (1.0f - freio / v) : glm::vec2(0.0f);
            o.vel.x = vh.x;
            o.vel.z = vh.y;
            o.vel_ang *= std::exp(-3.0f * h);

            // Tomba se não está apoiado de forma estável (veja Tombamento)
            bool tombando = Tombamento(o, h);

            // Assentar: quando está devagar e estável, gira aos poucos até
            // que o eixo local mais próximo da vertical fique exatamente na
            // vertical (o objeto termina deitado sobre uma face, e não
            // "flutuando" na quina)
            if (!tombando && v < 2.0f && std::fabs(o.vel.y) < 0.5f)
            {
                glm::vec3 cima(0.0f, 1.0f, 0.0f), melhor(0.0f);
                float maior = -1.0f;
                for (int k = 0; k < 3; ++k)
                {
                    glm::vec3 eixo = glm::vec3(o.rotacao[k]); // coluna k = eixo local no mundo
                    float d = glm::dot(eixo, cima);
                    if (std::fabs(d) > maior) { maior = std::fabs(d); melhor = (d >= 0.0f) ? eixo : -eixo; }
                }
                glm::vec3 giro = glm::cross(melhor, cima);
                float s = glm::length(giro);
                if (s > 1e-4f)
                {
                    float ang = std::atan2(s, glm::dot(melhor, cima)) * std::min(1.0f, 6.0f * h);
                    o.rotacao = Matrix_Rotate(ang, glm::vec4(giro / s, 0.0f)) * o.rotacao;
                }
                o.vel_ang *= std::exp(-8.0f * h);
            }
        }
    }

    // 3) e 4): contatos. Resolvidos algumas vezes por passo, para que pilhas
    // de objetos (ex: um destroço imprensado entre o carro do jogador e outro
    // carro) também se separem.
    for (int iteracao = 0; iteracao < 4; ++iteracao)
        ResolverContatos();
}

// true se a faixa "faixa" está livre para o carro i entrar nela: nada no
// trecho ao lado e à frente dele, e o jogador não vem vindo por ela (senão
// o carro "fecharia" o jogador)
static bool PodeEntrarNaFaixa(size_t i, int faixa)
{
    if (faixa < 0 || faixa > 2)
        return false;
    const Obstaculo& o = g_Obstaculos[i];
    float x = XFaixa(faixa);
    AABB trecho = { glm::vec3(x - 1.1f, 0.0f, o.pos.z - 2.0f - (8.0f + 1.5f * o.vel_atual)),
                    glm::vec3(x + 1.1f, 3.0f, o.pos.z + 2.0f + 5.0f) };
    for (size_t j = 0; j < g_Obstaculos.size(); ++j)
        if (j != i && Intersecao_AABB_AABB(trecho, CaixaMundo(g_Obstaculos[j])))
            return false;
    // Jogador: o trecho que ele percorre (em relação ao carro) enquanto a
    // troca de faixa acontece (~2.5 s), mais uma folga
    float aproximacao = std::max(15.0f, (g_Vel - o.vel_atual) * 2.5f + 10.0f);
    AABB jogador = { glm::vec3(x - 1.4f, 0.0f, o.pos.z - 4.0f), glm::vec3(x + 1.4f, 3.0f, o.pos.z + aproximacao) };
    return !Intersecao_AABB_AABB(jogador, CaixaCarro()) && !FaixaReservada(faixa, o.pos.z - 10.0f);
}

// Carro lento (ainda não atingido): dirige como gente. Olha o que tem à
// frente na faixa dele:
//   - outro carro andando: acompanha a velocidade dele, mantendo distância;
//   - algo parado (entulho, cone, carro batido): dá seta e troca de faixa,
//     se a do lado estiver livre; se não, freia aos poucos e espera.
// Tudo baseado em delta t, com aceleração e freada suaves.
static void DirigirCarroLento(size_t i, float dt)
{
    Obstaculo& o = g_Obstaculos[i];
    AABB eu = CaixaMundo(o);

    // O que está mais perto à frente, na mesma faixa (sobrepõe em x)
    float folga = 1e9f;
    int   lider = -1;
    for (size_t j = 0; j < g_Obstaculos.size(); ++j)
    {
        if (j == i)
            continue;
        AABB c = CaixaMundo(g_Obstaculos[j]);
        if (c.max.x > eu.min.x + 0.15f && c.min.x < eu.max.x - 0.15f && c.max.z <= eu.min.z + 0.5f)
        {
            float d = eu.min.z - c.max.z;
            if (d < folga) { folga = d; lider = (int)j; }
        }
    }

    int   faixa_atual = (int)std::round(o.x_alvo / LARGURA_FAIXA) + 1;
    bool  trocando = std::fabs(o.x_alvo - o.pos.x) > 0.05f;
    float atencao  = 6.0f + 1.5f * o.vel_atual; // distância em que ele começa a reagir
    float alvo     = o.vel_z;

    if (lider >= 0 && folga < atencao)
    {
        const Obstaculo& l = g_Obstaculos[lider];
        bool lider_anda = (l.tipo == OBS_CARRO && !l.atingido && l.vel_atual > 0.5f);
        float vel_lider = lider_anda ? l.vel_atual : 0.0f;

        // Atrás de algo parado: tenta desviar pela faixa do lado
        if (!lider_anda && !trocando)
        {
            int lado = (Aleatorio() < 0.5f) ? -1 : 1;
            if (PodeEntrarNaFaixa(i, faixa_atual + lado))
                o.x_alvo = XFaixa(faixa_atual + lado);
            else if (PodeEntrarNaFaixa(i, faixa_atual - lado))
                o.x_alvo = XFaixa(faixa_atual - lado);
            trocando = std::fabs(o.x_alvo - o.pos.x) > 0.05f;
        }

        // Velocidade que mantém uma distância segura (~2.5 m parado, mais
        // andando). Trocando de faixa, pode chegar até 1 m do obstáculo
        // enquanto sai de trás dele (quando não sobrepõe mais em x, ele deixa
        // de ser o "líder" e o carro volta à velocidade normal).
        alvo = std::min(alvo, vel_lider + 1.1f * std::max(0.0f, folga - 2.5f));
        if (trocando)
            alvo = std::max(alvo, std::min(o.vel_z, 1.1f * std::max(0.0f, folga - 1.0f)));
        if (folga < 1.0f && !trocando)
            alvo = std::min(alvo, vel_lider); // não encosta
    }

    // Acelera devagar e freia mais forte
    float taxa = (alvo < o.vel_atual) ? 4.0f : 1.2f;
    o.vel_atual += (alvo - o.vel_atual) * std::min(1.0f, taxa * dt);
    o.vel_atual  = std::max(0.0f, o.vel_atual);
    o.pos.z     -= o.vel_atual * dt;
    o.giro      += o.vel_atual * dt / RAIO_RODA;

    // Troca de faixa: anda de lado a até 2.4 m/s e gira um pouco a frente
    // para o lado da curva
    float dx    = o.x_alvo - o.pos.x;
    float passo = std::max(-2.4f * dt, std::min(2.4f * dt, dx));
    o.pos.x    += passo;
    float vel_lateral = (dt > 0.0f) ? passo / dt : 0.0f;
    o.rotacao = Matrix_Rotate_Y(-std::atan2(vel_lateral, std::max(o.vel_atual, 2.0f)));

    // Lanternas de freio acesas quando está freando ou parado
    o.fase = (alvo < o.vel_atual - 0.3f || o.vel_atual < 0.5f) ? 1.0f : 0.0f;
}

static void AtualizarObstaculos(float dt)
{
    AABB carro = CaixaCarro();
    glm::vec3 vel_carro(g_VelLateral, 0.0f, -g_Vel);

    for (size_t i = 0; i < g_Obstaculos.size(); ++i)
    {
        Obstaculo& o = g_Obstaculos[i];
        if (o.atingido)
            continue; // simulado em PassoFisica()

        if (o.tipo == OBS_CARRO)
            DirigirCarroLento(i, dt);

        // Batida (AABB x AABB): o obstáculo recebe um impulso do carro,
        // conforme as massas, e passa a ser simulado pela física. Durante a
        // invulnerabilidade ele é arremessado, mas não tira vida.
        if (g_Fase == FASE_CORRENDO && Intersecao_AABB_AABB(carro, CaixaMundo(o)))
        {
            glm::vec3 n = o.pos - g_PosCarro; // do carro para o obstáculo
            n.y = 0.0f;
            n = (glm::length(n) > 1e-3f) ? glm::normalize(n) : glm::vec3(0.0f, 0.0f, -1.0f);

            Soltar(o);
            float vn  = glm::dot(o.vel - vel_carro, n);
            if (vn < 0.0f)
            {
                float imp = -(1.0f + RESTITUICAO) * vn / (1.0f / Massa(o.tipo) + 1.0f / MASSA_JOGADOR);
                o.vel += n * (imp / Massa(o.tipo));
            }
            // A frente do carro levanta o objeto (mais os leves) e o faz girar
            o.vel.y += std::min(8.0f, 2.0f + 0.25f * g_Vel * 40.0f / (40.0f + Massa(o.tipo)));
            o.vel.x += (Aleatorio() - 0.5f) * 2.0f;
            ImpulsoAngular(o, 0.15f * g_Vel);

            if (g_Invulneravel <= 0.0f)
            {
                g_Vidas   -= 1;
                g_Batidas += 1;
                g_Invulneravel = 1.5f;
                g_Vel   *= 0.45f;
                g_Tremor = 1.0f;
                g_Mensagem = (g_Vidas > 0) ? "BATIDA!" : "PERDA TOTAL!";
                g_TempoMensagem = 1.2f;
                if (g_Vidas <= 0)
                    Terminar(1);
            }
        }
    }

    // Física dos objetos arremessados, em passos de no máximo 1/120 s
    int passos = std::max(1, (int)std::ceil(dt / (1.0f / 120.0f)));
    for (int k = 0; k < passos; ++k)
        PassoFisica(dt / passos);

    // Remove o que ficou para trás da câmera ou foi parar muito longe (e as
    // reservas de faixa que já ficaram para trás)
    float limite = g_PosCarro.z + 25.0f;
    g_Reservas.erase(std::remove_if(g_Reservas.begin(), g_Reservas.end(),
        [&](const Reserva& r) { return r.z_frente > limite; }), g_Reservas.end());
    g_Obstaculos.erase(std::remove_if(g_Obstaculos.begin(), g_Obstaculos.end(),
        [&](const Obstaculo& o) { return o.pos.z > limite || std::fabs(o.pos.x) > 80.0f; }),
        g_Obstaculos.end());
}

// Junta os objetos que o carro está empurrando: os que encostam na frente
// dele e, em cadeia, os que encostam na frente desses. Soma o atrito (a
// força que eles fazem contra o carro) e a massa deles.
static void CalcularCarga(float dt)
{
    AABB frente = CaixaCarro();
    frente.max.z  = g_PosCarro.z - 1.2f;   // só a parte da frente do carro
    frente.min.z -= 0.30f;                 // e um pouco à frente do para-choque
    frente.min.x += 0.10f;
    frente.max.x -= 0.10f;

    auto folga = [](AABB c, float f) { c.min -= glm::vec3(f); c.max += glm::vec3(f); return c; };
    auto centro_z = [](const AABB& c) { return 0.5f * (c.min.z + c.max.z); };

    std::vector<AABB> caixas(g_Obstaculos.size());
    for (size_t i = 0; i < g_Obstaculos.size(); ++i)
        caixas[i] = CaixaMundo(g_Obstaculos[i]);

    std::vector<char>   na_pilha(g_Obstaculos.size(), 0);
    std::vector<size_t> fila;
    for (size_t i = 0; i < g_Obstaculos.size(); ++i)
        if (Intersecao_AABB_AABB(folga(caixas[i], 0.05f), frente) && centro_z(caixas[i]) < g_PosCarro.z)
        {
            na_pilha[i] = 1;
            fila.push_back(i);
        }
    for (size_t f = 0; f < fila.size(); ++f) // busca em largura pela pilha
    {
        AABB c = folga(caixas[fila[f]], 0.10f);
        for (size_t k = 0; k < g_Obstaculos.size(); ++k)
            if (!na_pilha[k] && Intersecao_AABB_AABB(c, caixas[k]) &&
                centro_z(caixas[k]) < centro_z(caixas[fila[f]]) + 0.3f) // à frente (ou do lado)
            {
                na_pilha[k] = 1;
                fila.push_back(k);
            }
    }

    // Só resiste quem está apoiado no chão (o que está voando não atrita)
    float forca = 0.0f, massa = 0.0f;
    for (size_t i : fila)
    {
        const Obstaculo& o = g_Obstaculos[i];
        if (o.atingido && !o.no_chao)
            continue;
        forca += Atrito(o.tipo) * Massa(o.tipo) * GRAVIDADE;
        massa += Massa(o.tipo);
    }
    g_Empurrados = (int)fila.size();

    // Suavizado: os destroços quicam e o contato vai e volta
    float k = std::min(1.0f, 6.0f * dt);
    g_Carga      += (forca - g_Carga) * k;
    g_MassaCarga += (massa - g_MassaCarga) * k;
}

// Velocidade máxima possível empurrando a carga atual (m/s)
static float VelocidadeMaximaComCarga()
{
    if (g_Carga >= TRACAO_MAXIMA)
        return 0.0f; // pneus patinam: o carro não sai do lugar
    return POTENCIA_MOTOR / std::max(1.0f, g_Carga);
}

static void AtualizarMoedas(float dt)
{
    AABB carro = CaixaCarro();
    for (Moeda& m : g_ListaMoedas)
    {
        if (m.coletada)
            m.t_coleta += dt;
        else if (g_Fase == FASE_CORRENDO && Intersecao_Esfera_AABB(m.pos, RAIO_MOEDA, carro))
        {
            // Coleta (esfera x AABB)
            m.coletada = true;
            g_Moedas  += 1;
        }
    }

    float limite = g_PosCarro.z + 25.0f;
    g_ListaMoedas.erase(std::remove_if(g_ListaMoedas.begin(), g_ListaMoedas.end(),
        [&](const Moeda& m) { return m.pos.z > limite || (m.coletada && m.t_coleta > 0.4f); }),
        g_ListaMoedas.end());
}

void Corrida_Atualizar(GLFWwindow* window, float dt)
{
    if (!g_Ativa)
        return;

    g_TempoFase  += dt;
    g_TempoTotal += dt;
    g_TempoMensagem = std::max(0.0f, g_TempoMensagem - dt);

    // Entrada do teclado
    auto tecla = [&](int k) { return glfwGetKey(window, k) == GLFW_PRESS; };
    float lateral = 0.0f, acelerador = 0.0f;
    if (g_Fase == FASE_CORRENDO)
    {
        if (tecla(GLFW_KEY_A) || tecla(GLFW_KEY_LEFT))  lateral -= 1.0f;
        if (tecla(GLFW_KEY_D) || tecla(GLFW_KEY_RIGHT)) lateral += 1.0f;
        if (tecla(GLFW_KEY_W) || tecla(GLFW_KEY_UP))    acelerador += 1.0f;
        if (tecla(GLFW_KEY_S) || tecla(GLFW_KEY_DOWN))  acelerador -= 1.0f;

        g_TempoCorrida += dt;
        if (g_TempoCorrida >= TEMPO_EVENTO)
            Terminar(0);
    }

    if (g_Fase == FASE_CONTAGEM && g_TempoFase >= TEMPO_CONTAGEM)
    {
        g_Fase      = FASE_CORRENDO;
        g_TempoFase = 0.0f;
        g_Mensagem  = "JA!";
        g_TempoMensagem = 0.8f;
    }

    // Velocidade: a "de cruzeiro" aumenta com o tempo de corrida. W acelera
    // além dela, S freia. Fora da corrida o carro para.
    float cruzeiro = std::min(34.0f, 17.0f + 0.28f * g_TempoCorrida);
    float alvo = 0.0f;
    if (g_Fase == FASE_CORRENDO)
        alvo = (acelerador > 0.0f) ? 1.3f * cruzeiro : (acelerador < 0.0f) ? 7.0f : cruzeiro;
    float taxa = (alvo < g_Vel) ? (g_Fase == FASE_FIM ? 1.2f : 2.5f) : 0.9f;
    if (V().chuva)
        taxa *= 0.6f; // pista molhada: acelera e freia pior

    float limite_carga = VelocidadeMaximaComCarga();
    if (g_Carga > 50.0f && alvo > limite_carga)
    {
        // Empurrando destroços: o atrito deles freia o carro (a = F / m,
        // com a massa do carro mais a da carga) até a velocidade que o motor
        // consegue manter; abaixo dela, o que sobra da força acelera
        float massa_total = MASSA_JOGADOR + g_MassaCarga;
        if (g_Vel > limite_carga)
            g_Vel = std::max(limite_carga, g_Vel - g_Carga / massa_total * dt);
        else
        {
            float sobra = std::max(0.0f, std::min(TRACAO_MAXIMA, POTENCIA_MOTOR / std::max(g_Vel, 1.0f)) - g_Carga);
            g_Vel = std::min(limite_carga, g_Vel + sobra / massa_total * dt);
        }
    }
    else
        g_Vel += (alvo - g_Vel) * std::min(1.0f, taxa * dt);
    g_Freando = (alvo < g_Vel - 0.5f) || g_Fase != FASE_CORRENDO;
    g_PosCarro.z -= g_Vel * dt;

    // Movimento lateral com inércia, limitado às bordas da pista. Na chuva a
    // aderência é menor: o carro demora a responder e continua deslizando.
    g_VelLateral += (8.0f * lateral - g_VelLateral) * std::min(1.0f, V().aderencia * dt);
    g_PosCarro.x += g_VelLateral * dt;
    float limite = MEIA_PISTA - 0.85f;
    if (std::fabs(g_PosCarro.x) > limite)
    {
        g_PosCarro.x = (g_PosCarro.x > 0.0f) ? limite : -limite;
        g_VelLateral = 0.0f;
    }

    // Rodas: ângulo = distância percorrida / raio. Presas atrás de muito
    // entulho, as rodas patinam (giram sem o carro andar).
    bool patinando = g_Fase == FASE_CORRENDO && g_Carga >= TRACAO_MAXIMA && acelerador >= 0.0f;
    g_GiroRodas += (patinando ? std::max(g_Vel, 12.0f) : g_Vel) * dt / RAIO_RODA;
    if (patinando)
        g_Tremor = std::max(g_Tremor, 0.25f);

    g_Invulneravel = std::max(0.0f, g_Invulneravel - dt);
    g_Tremor       = std::max(0.0f, g_Tremor - 2.0f * dt);

    // Gera novas linhas de obstáculos à frente do carro
    while (g_ProximaLinha > g_PosCarro.z - VISTA_FRENTE)
    {
        GerarLinha(g_ProximaLinha);
        float dif = Dificuldade(g_ProximaLinha);
        g_ProximaLinha -= 30.0f - 10.0f * dif + 8.0f * Aleatorio();
    }

    AtualizarObstaculos(dt);
    CalcularCarga(dt);
    AtualizarMoedas(dt);
    AtualizarCamera(dt);
}

// ---------------------------------------------------------------------------
// Câmera e iluminação

glm::mat4 Corrida_MatrizView()
{
    // Tremor da câmera depois de uma batida
    glm::vec3 tremor = g_Tremor * glm::vec3(0.18f * std::sin(g_TempoTotal * 53.0f),
                                            0.12f * std::sin(g_TempoTotal * 41.0f), 0.0f);
    glm::vec3 c = g_CamPos + tremor;
    glm::vec3 v = g_CamAlvo - c;
    return Matrix_Camera_View(glm::vec4(c, 1.0f), glm::vec4(v, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
}

// Relâmpago (só na chuva): de vez em quando o céu clareia por um instante.
// O momento de cada um é sorteado pelo hash do intervalo de 6 s.
static float Relampago()
{
    if (!V().chuva)
        return 0.0f;
    int   n = (int)std::floor(g_TempoTotal / 6.0f);
    float t = g_TempoTotal - n * 6.0f - 5.0f * Hash(n, 777);
    if (Hash(n, 778) > 0.6f || t < 0.0f || t > 0.35f)
        return 0.0f;
    return (t < 0.08f || (t > 0.18f && t < 0.24f)) ? 1.0f : 0.3f; // pisca duas vezes
}

glm::vec3 Corrida_CorCeu()
{
    return glm::mix(V().ceu, glm::vec3(0.85f, 0.87f, 0.95f), 0.6f * Relampago());
}

// Posição e orientação do carro do jogador: inclina na direção da curva
static glm::mat4 MatrizCarroJogador()
{
    return Matrix_Translate(g_PosCarro.x, 0.0f, g_PosCarro.z)
         * Matrix_Rotate_Y(PI - 0.035f * g_VelLateral)
         * Matrix_Rotate_Z(-0.012f * g_VelLateral);
}

glm::vec3 Corrida_DirecaoLuz()
{
    return V().dir_sol;
}

glm::vec3 Corrida_FocoSombra()
{
    // O mapa de sombra cobre a pista logo à frente do carro (o que a câmera
    // mais vê); mais longe, a neblina já esconde
    return glm::vec3(0.0f, 0.0f, g_PosCarro.z - 20.0f);
}

static void EnviarIluminacao()
{
    // Tarde de sol: luz direcional do sol + ambiente. A lâmpada da casa fica
    // apagada e longe. A neblina tem a cor do céu (em espaço linear), para a
    // estrada "sumir" no horizonte.
    // Cada cenário tem a sua luz (veja VARIACOES)
    const InfoVariacao& v = V();
    glm::vec3 ambiente = v.ambiente + glm::vec3(0.9f) * Relampago();
    glUniform4f(g_sun_direction_uniform, v.dir_sol.x, v.dir_sol.y, v.dir_sol.z, 0.0f);
    glUniform3f(g_sun_color_uniform, v.cor_sol.x, v.cor_sol.y, v.cor_sol.z);
    glUniform3f(g_ambient_color_uniform, ambiente.x, ambiente.y, ambiente.z);

    // À noite: os postes mais próximos (luz em cone para baixo; intensidade
    // > 1.5 faz o shader tratar a lâmpada como poste)
    std::vector<glm::vec4> luzes;
    if (v.noite)
    {
        int k1 = (int)std::floor((g_PosCarro.z + 20.0f) / TAM_BLOCO);
        for (int k = k1; (int)luzes.size() < MAX_LAMPADAS; --k)
        {
            float x = (k & 1) ? MEIA_PISTA + 1.2f : -MEIA_PISTA - 1.2f; // mesma conta de DesenharEstrada
            float x_lampada = (x > 0.0f) ? x - 1.55f : x + 1.55f;       // ponta do braço
            luzes.push_back(glm::vec4(x_lampada, 5.25f, k * TAM_BLOCO + 12.0f, 14.0f));
        }
    }
    glUniform1i(g_lamp_count_uniform, (GLint)luzes.size());
    if (!luzes.empty())
        glUniform4fv(g_lamp_position_uniform, (GLsizei)luzes.size(), glm::value_ptr(luzes[0]));
    glUniform3f(g_lamp_color_uniform, 2.1f, 1.85f, 1.35f);

    // Faróis do carro do jogador: dois holofotes nas posições dos faróis do
    // modelo, apontados para a frente e um pouco para baixo, girando junto
    // com o carro. Acesos à noite e, mais fracos, na chuva e na neblina.
    float forca_farol = v.noite ? 2.4f : (v.chuva || g_Variacao == VAR_NEBLINA) ? 0.8f : 0.0f;
    if (forca_farol > 0.0f)
    {
        glm::mat4 M = MatrizCarroJogador();
        glm::vec4 pos[2] = { M * glm::vec4( 0.68f, 0.67f, 2.05f, 1.0f),
                             M * glm::vec4(-0.68f, 0.67f, 2.05f, 1.0f) };
        pos[0].w = pos[1].w = forca_farol;
        glm::vec3 dir = glm::normalize(glm::vec3(M * glm::vec4(0.0f, -0.09f, 1.0f, 0.0f)));
        glUniform1i(g_farol_count_uniform, 2);
        glUniform4fv(g_farol_pos_uniform, 2, glm::value_ptr(pos[0]));
        glUniform4f(g_farol_dir_uniform, dir.x, dir.y, dir.z, 0.0f);
        glUniform3f(g_farol_color_uniform, 1.0f, 0.95f, 0.82f);
    }
    else
        glUniform1i(g_farol_count_uniform, 0);
    glUniform1f(g_time_uniform, g_TempoTotal);
    glUniform1i(g_tv_on_uniform, 0);

    glm::vec3 neblina = glm::pow(Corrida_CorCeu(), glm::vec3(2.2f));
    glUniform4f(g_fog_uniform, neblina.r, neblina.g, neblina.b, v.neblina);
    SemBrilho();
}

// ---------------------------------------------------------------------------
// Desenho da estrada e do cenário

static void Arvore(float x, float z, float h)
{
    // Mesmo "billboard" das plantas do jardim: dois planos cruzados com a
    // textura de folhagem (o fundo azul é descartado no shader)
    glm::mat4 base = Matrix_Translate(x, -0.18f * h, z);
    Caixa(base,                              MAT_FOLHAGEM, glm::vec3(-h / 2, 0.0f, -0.002f), glm::vec3(h / 2, h, 0.002f));
    Caixa(base * Matrix_Rotate_Y(PI / 2.0f), MAT_FOLHAGEM, glm::vec3(-h / 2, 0.0f, -0.002f), glm::vec3(h / 2, h, 0.002f));
}

static void Poste(float x, float z)
{
    // O braço aponta para o centro da pista
    glm::mat4 M = Matrix_Translate(x, 0.0f, z) * Matrix_Rotate_Y(x > 0.0f ? -PI / 2.0f : PI / 2.0f);
    Cor(glm::vec3(0.62f, 0.64f, 0.66f)); // aço galvanizado
    Caixa(M, MAT_ACO, glm::vec3(-0.07f, 0.0f, -0.07f), glm::vec3(0.07f, 5.5f, 0.07f));
    Caixa(M, MAT_ACO, glm::vec3(-0.04f, 5.35f, 0.0f), glm::vec3(0.04f, 5.45f, 1.6f));
    if (V().noite)
    {
        Brilho(glm::vec3(1.0f, 0.88f, 0.60f)); // lâmpada acesa
        Caixa(M, MAT_UI, glm::vec3(-0.15f, 5.25f, 1.3f), glm::vec3(0.15f, 5.40f, 1.8f));
        SemBrilho();
    }
    else
    {
        Cor(glm::vec3(0.92f, 0.92f, 0.85f));
        Caixa(M, MAT_PINTURA, glm::vec3(-0.15f, 5.25f, 1.3f), glm::vec3(0.15f, 5.40f, 1.8f));
    }
}

// Casa da beira da estrada: estilo sorteado pelo índice do bloco (sempre o
// mesmo para o mesmo bloco), de frente para a pista
static void CasaBeiraEstrada(float x, float z, int k, int sal, bool detalhes)
{
    static const glm::vec3 paredes[] = {
        glm::vec3(0.93f, 0.85f, 0.60f), glm::vec3(0.72f, 0.83f, 0.66f), glm::vec3(0.92f, 0.92f, 0.88f),
        glm::vec3(0.93f, 0.74f, 0.70f), glm::vec3(0.62f, 0.72f, 0.84f), glm::vec3(0.88f, 0.80f, 0.70f),
    };
    static const glm::vec3 telhados[] = {
        glm::vec3(0.62f, 0.26f, 0.18f), glm::vec3(0.32f, 0.32f, 0.35f), glm::vec3(0.45f, 0.30f, 0.22f),
        glm::vec3(0.26f, 0.33f, 0.46f),
    };
    EstiloCasa e;
    e.largura      = 8.0f + 3.0f * Hash(k, sal + 1);
    e.profundidade = 7.0f + 1.5f * Hash(k, sal + 2);
    e.andares      = (Hash(k, sal + 3) < 0.4f) ? 2 : 1;
    float p = Hash(k, sal + 4);
    e.parede       = (p < 0.25f) ? PAREDE_TIJOLO : (p < 0.5f) ? PAREDE_TABUAS : PAREDE_REBOCO;
    e.cor_parede   = paredes[std::min(5, (int)(Hash(k, sal + 5) * 6.0f))];
    e.cor_telhado  = telhados[std::min(3, (int)(Hash(k, sal + 6) * 4.0f))];
    e.cor_porta    = glm::vec3(0.30f + 0.5f * Hash(k, sal + 7), 0.18f, 0.12f);
    e.garagem      = Hash(k, sal + 8) < 0.4f;
    e.chamine      = Hash(k, sal + 9) < 0.5f;
    // A frente da casa (+z no modelo) fica virada para a pista (eixo x)
    float rot = (x > 0.0f) ? -PI / 2.0f : PI / 2.0f;
    Cenario_Casa(Matrix_Translate(x, 0.0f, z) * Matrix_Rotate_Y(rot), e, detalhes);
}

static void DesenharEstrada()
{
    g_CenarioNoite = V().noite; // janelas das casas acesas à noite

    glm::mat4 I = Matrix_Identity();
    // No passo do mapa de sombra, só o trecho que o mapa cobre
    float frente = Cena_PassoSombra() ? 75.0f : VISTA_FRENTE;
    int k0 = (int)std::floor((g_PosCarro.z - frente) / TAM_BLOCO);
    int k1 = (int)std::floor((g_PosCarro.z + 30.0f) / TAM_BLOCO);

    for (int k = k0; k <= k1; ++k)
    {
        float z0 = k * TAM_BLOCO, z1 = z0 + TAM_BLOCO;

        // Pista (textura com as faixas já pintadas), meio-fio e gramado
        Caixa(I, MAT_PISTA, glm::vec3(-MEIA_PISTA - 0.4f, -0.10f, z0), glm::vec3(MEIA_PISTA + 0.4f, 0.0f, z1));
        Cor(glm::vec3(0.70f, 0.70f, 0.68f));
        for (int s = -1; s <= 1; s += 2)
        {
            Caixa(I, MAT_CONCRETO, glm::vec3(s * (MEIA_PISTA + 0.4f), -0.10f, z0), glm::vec3(s * (MEIA_PISTA + 0.6f), 0.12f, z1));
            Caixa(I, MAT_GRAMA,   glm::vec3(s * (MEIA_PISTA + 0.6f), -0.12f, z0), glm::vec3(s * 70.0f, 0.0f, z1));
        }

        // As faixas (bordas e divisórias tracejadas) já vêm desenhadas na
        // textura da pista (MAT_PISTA no fragment shader).

        // Cenário sorteado pelo índice do bloco (sempre o mesmo para o mesmo
        // k): postes, árvores (planas e 3D), arbustos, pedras, cercas,
        // outdoors e casas (veja cenario.h)
        Poste((k & 1) ? MEIA_PISTA + 1.2f : -MEIA_PISTA - 1.2f, z0 + 12.0f);

        // Nível de detalhe pela distância: a neblina já esconde metade da cor
        // a ~100 m, então os objetos pequenos de longe não são desenhados
        float distancia = g_PosCarro.z - z1;
        bool perto   = distancia < 90.0f;
        bool medio   = distancia < 110.0f;
        bool visivel = distancia < 150.0f;

        for (int s = -1; s <= 1; s += 2)
        {
            int base = (s + 1) * 50; // "sal" diferente para cada lado da pista
            bool tem_casa = Hash(k, base + 40) < 0.45f;
            float limite_arvores = tem_casa ? 12.0f : 22.0f; // árvores não entram na casa

            for (int j = 0; j < 2; ++j)
            {
                int sal = base + j;
                float x = s * (MEIA_PISTA + 5.0f + (limite_arvores - 4.0f) * Hash(k, sal));
                float z = z0 + TAM_BLOCO * Hash(k, sal + 5);
                Arvore(x, z, 5.0f + 4.0f * Hash(k, sal + 7));
            }
            for (int j = 0; j < 2 && visivel; ++j) // árvores 3D: uma de copa redonda e um pinheiro
            {
                int sal = base + 10 + j;
                float x = s * (MEIA_PISTA + 6.0f + (limite_arvores - 5.0f) * Hash(k, sal));
                float z = z0 + TAM_BLOCO * Hash(k, sal + 5);
                Cenario_Arvore(Matrix_Translate(x, 0.0f, z), 5.5f + 3.5f * Hash(k, sal + 7), j, Hash(k, sal + 9));
            }
            for (int j = 0; j < 2 && perto; ++j) // arbustos perto do meio-fio
            {
                int sal = base + 20 + j;
                float x = s * (MEIA_PISTA + 2.0f + 1.0f * Hash(k, sal));
                float z = z0 + TAM_BLOCO * Hash(k, sal + 5);
                Cenario_Arbusto(Matrix_Translate(x, 0.0f, z), 0.8f + 0.5f * Hash(k, sal + 7), Hash(k, sal + 9));
            }
            if (perto && Hash(k, base + 30) < 0.5f)
                Cenario_Pedra(Matrix_Translate(s * (MEIA_PISTA + 3.0f + 3.0f * Hash(k, base + 31)), 0.0f,
                                               z0 + TAM_BLOCO * Hash(k, base + 32)),
                              0.4f + 0.5f * Hash(k, base + 33), Hash(k, base + 34));
            if (Hash(k, base + 35) < 0.35f) // cerca branca ao longo da pista
                Cenario_Cerca(Matrix_Translate(s * (MEIA_PISTA + 4.2f), 0.0f, z0 + 2.0f) * Matrix_Rotate_Y(-PI / 2.0f), 20.0f, perto);
            if (Hash(k, base + 36) < 0.15f) // outdoor de frente para quem vem pela pista
            {
                static const glm::vec3 fundos[] = { glm::vec3(0.15f, 0.35f, 0.75f), glm::vec3(0.85f, 0.20f, 0.15f),
                                                    glm::vec3(0.15f, 0.55f, 0.30f), glm::vec3(0.95f, 0.75f, 0.10f) };
                int c = std::min(3, (int)(Hash(k, base + 37) * 4.0f));
                Cenario_Outdoor(Matrix_Translate(s * (MEIA_PISTA + 8.0f), 0.0f, z0 + 6.0f) * Matrix_Rotate_Y(-s * 0.35f),
                                fundos[c], fundos[(c + 2) % 4]);
            }
            if (tem_casa)
                CasaBeiraEstrada(s * (MEIA_PISTA + 20.0f + 6.0f * Hash(k, base + 50)), z0 + 12.0f, k, base + 60, medio);
        }
    }
}

static void DesenharObstaculo(const Obstaculo& o)
{
    // Posição + orientação calculadas pela física (identidade se parado)
    glm::mat4 M = MatrizObstaculo(o);

    const glm::vec3 laranja(0.98f, 0.42f, 0.05f), branco(0.95f, 0.95f, 0.95f);

    switch (o.tipo)
    {
        case OBS_CONE:
            // Pilha de caixas cada vez menores, plástico laranja com faixa branca
            Cor(laranja);
            Caixa(M, MAT_PLASTICO, glm::vec3(-0.28f, 0.00f, -0.28f), glm::vec3(0.28f, 0.05f, 0.28f));
            Caixa(M, MAT_PLASTICO, glm::vec3(-0.20f, 0.05f, -0.20f), glm::vec3(0.20f, 0.30f, 0.20f));
            Caixa(M, MAT_PLASTICO, glm::vec3(-0.11f, 0.48f, -0.11f), glm::vec3(0.11f, 0.66f, 0.11f));
            Caixa(M, MAT_PLASTICO, glm::vec3(-0.06f, 0.66f, -0.06f), glm::vec3(0.06f, 0.80f, 0.06f));
            Cor(branco);
            Caixa(M, MAT_PLASTICO, glm::vec3(-0.155f, 0.30f, -0.155f), glm::vec3(0.155f, 0.48f, 0.155f));
            break;

        case OBS_CAIXAS:
            Caixa(M, MAT_MADEIRA, glm::vec3(-0.65f, 0.0f, -0.65f), glm::vec3(0.65f, 1.1f, 0.65f));
            Caixa(M * Matrix_Rotate_Y(0.4f), MAT_MADEIRA, glm::vec3(-0.4f, 1.1f, -0.4f), glm::vec3(0.4f, 1.75f, 0.4f));
            break;

        case OBS_BARREIRA:
        {
            Cor(glm::vec3(0.45f, 0.45f, 0.48f));
            for (int s = -1; s <= 1; s += 2) // pés
            {
                Caixa(M, MAT_ACO, glm::vec3(s * 1.0f - 0.05f, 0.0f, -0.05f), glm::vec3(s * 1.0f + 0.05f, 1.05f, 0.05f));
                Caixa(M, MAT_ACO, glm::vec3(s * 1.0f - 0.08f, 0.0f, -0.25f), glm::vec3(s * 1.0f + 0.08f, 0.06f, 0.25f));
            }
            // Placa de madeira pintada, listrada vermelho/branco
            for (int i = 0; i < 6; ++i)
            {
                Cor((i % 2) ? branco : glm::vec3(0.85f, 0.10f, 0.08f));
                float x0 = -1.2f + 0.4f * i;
                Caixa(M, MAT_MADEIRA_PINTADA, glm::vec3(x0, 0.6f, -0.07f), glm::vec3(x0 + 0.4f, 1.05f, 0.07f));
            }
            break;
        }

        case OBS_CARRO:
            // Anda no sentido -z: a frente do modelo (+z) é girada 180 graus
        {
            // Seta: para o lado da troca de faixa. O modelo é girado 180
            // graus, então o lado +x do mundo é o lado -x do modelo.
            float dx = o.x_alvo - o.pos.x;
            int seta = o.atingido ? 0 : (dx > 0.05f) ? -1 : (dx < -0.05f) ? 1 : 0;
            Corrida_DesenharCarro(M * Matrix_Rotate_Y(PI), o.cor, o.giro, 0.0f, o.fase > 0.5f, seta);
        }
            break;
    }
}

static void DesenharMoedas()
{
    for (const Moeda& m : g_ListaMoedas)
    {
        // Gira em torno de Y e flutua; ao ser coletada sobe e encolhe
        float s = m.coletada ? std::max(0.0f, 1.0f - m.t_coleta / 0.4f) : 1.0f;
        float y = m.pos.y + (m.coletada ? 5.0f * m.t_coleta : 0.12f * std::sin(3.0f * g_TempoTotal + m.pos.z));
        glm::mat4 M = Matrix_Translate(m.pos.x, y, m.pos.z)
                    * Matrix_Rotate_Y(4.0f * g_TempoTotal + 0.3f * m.pos.z)
                    * Matrix_Scale(RAIO_MOEDA * s, RAIO_MOEDA * s, 0.08f * s);
        Cena_DesenharObjeto("the_sphere", M, MAT_MOEDA);
    }
}

// Chuva: riscos finos caindo em volta da câmera. Cada gota tem uma posição
// fixa no mundo (sorteada pelo hash), que se repete em uma caixa que
// acompanha o carro; elas caem com o tempo e ficam inclinadas pelo
// movimento do carro (velocidade relativa ao ar).
static void DesenharChuva()
{
    if (!V().chuva || Cena_PassoSombra()) // gota não faz sombra
        return;
    const int   N = 320;
    const float QUEDA = 14.0f;                 // m/s
    const float LARGURA = 26.0f, COMPRIMENTO = 48.0f, ALTURA = 10.0f;
    float inclinacao = -std::atan2(g_Vel, QUEDA);
    float base_z = g_PosCarro.z - COMPRIMENTO + 6.0f;
    auto repete = [](float v, float base, float tam) { return base + std::fmod(std::fmod(v - base, tam) + tam, tam); };

    Brilho(glm::vec3(0.62f, 0.66f, 0.74f));
    for (int i = 0; i < N; ++i)
    {
        float x = repete(Hash(i, 901) * LARGURA, g_CamPos.x - 0.5f * LARGURA, LARGURA);
        float z = repete(Hash(i, 902) * COMPRIMENTO, base_z, COMPRIMENTO);
        float y = repete(Hash(i, 903) * ALTURA - QUEDA * g_TempoTotal, 0.0f, ALTURA);
        glm::mat4 M = Matrix_Translate(x, y, z) * Matrix_Rotate_X(inclinacao);
        Caixa(M, MAT_UI, glm::vec3(-0.007f, 0.0f, -0.007f), glm::vec3(0.007f, 0.55f, 0.007f));
    }
    SemBrilho();
}

void Corrida_Desenhar()
{
    EnviarIluminacao();

    DesenharEstrada();

    for (const Obstaculo& o : g_Obstaculos)
        DesenharObstaculo(o);

    DesenharMoedas();
    DesenharChuva();

    // Carro do jogador: inclina na direção da curva; pisca depois de uma batida
    bool pisca = g_Invulneravel > 0.0f && std::fmod(g_Invulneravel, 0.2f) < 0.1f;
    if (!pisca)
        Corrida_DesenharCarro(MatrizCarroJogador(), COR_CARRO_JOGADOR, g_GiroRodas, -0.06f * g_VelLateral, g_Freando);

    // Desliga a neblina para o resto do quadro (interface)
    glUniform4f(g_fog_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
}

// ---------------------------------------------------------------------------
// Interface

static void TextoCentralizado(GLFWwindow* window, const std::string& s, float y, float escala)
{
    float cw = UI_LarguraCaractere(window) * escala;
    TextRendering_PrintString(window, s, -0.5f * cw * s.size(), y, escala);
}

void Corrida_DesenharHUD(GLFWwindow* window)
{
    if (!g_Ativa)
        return;

    float lh = UI_AlturaLinha(window);
    float cw = UI_LarguraCaractere(window);
    const glm::vec3 fundo(0.86f, 0.89f, 0.94f), borda(0.30f, 0.38f, 0.55f);

    // --- Placar (faixa no topo da tela) ---
    float topo_y0 = 1.0f - 2.6f * lh;
    float y1 = 1.0f - 0.85f * lh, y2 = 1.0f - 1.85f * lh;

    UI_Comecar();
    UI_Retangulo(-1.0f, topo_y0 - 0.01f, 1.0f, 1.0f, borda);
    UI_Retangulo(-1.0f, topo_y0, 1.0f, 1.0f, fundo);
    // Vidas: quadrados vermelhos (cinza = perdida)
    for (int i = 0; i < VIDAS; ++i)
    {
        float x0 = 0.50f + 6.5f * cw + i * 2.4f * cw;
        glm::vec3 c = (i < g_Vidas) ? glm::vec3(0.90f, 0.15f, 0.20f) : glm::vec3(0.60f, 0.62f, 0.66f);
        UI_Retangulo(x0, y2 - 0.35f * lh, x0 + 1.6f * cw, y2 + 0.35f * lh, c);
    }
    // Barra de tempo restante
    float frac = 1.0f - std::min(1.0f, g_TempoCorrida / TEMPO_EVENTO);
    UI_Retangulo(-0.15f, y2 - 0.28f * lh, 0.40f, y2 + 0.28f * lh, glm::vec3(0.25f, 0.27f, 0.32f));
    if (frac > 0.0f)
        UI_Retangulo(-0.15f, y2 - 0.28f * lh, -0.15f + 0.55f * frac, y2 + 0.28f * lh,
                     frac > 0.25f ? glm::vec3(0.25f, 0.70f, 0.95f) : glm::vec3(0.95f, 0.45f, 0.20f));
    UI_Terminar();

    char buf[64];
    UI_Texto(window, "EVENTO BONUS: CORRIDA", -0.97f, y1);
    snprintf(buf, sizeof(buf), "Moedas: %d", g_Moedas);
    UI_Texto(window, buf, -0.97f, y2);
    snprintf(buf, sizeof(buf), "Distancia: %d m", (int)(-g_PosCarro.z));
    UI_Texto(window, buf, -0.60f, y2);
    snprintf(buf, sizeof(buf), "Tempo: %2d s", (int)std::ceil(TEMPO_EVENTO - std::min(TEMPO_EVENTO, g_TempoCorrida)));
    UI_Texto(window, buf, -0.15f, y1);
    snprintf(buf, sizeof(buf), "%3d km/h", (int)(g_Vel * 3.6f));
    UI_Texto(window, buf, 0.25f, y1);
    UI_Texto(window, "Vidas", 0.50f, y2);

    // --- Controles (rodapé) ---
    if (g_Fase != FASE_FIM)
    {
        std::string ajuda = "A/D ou setas: desviar   W/S: acelerar/frear   Esc: encerrar";
        UI_Comecar();
        UI_Retangulo(-1.0f, -1.0f, 1.0f, -1.0f + 1.3f * lh, fundo);
        UI_Terminar();
        UI_Texto(window, ajuda, -0.97f, -1.0f + 0.65f * lh);
    }

    // --- Destroços empurrados: quanto eles estão segurando o carro ---
    if (g_Fase == FASE_CORRENDO && g_Carga > 300.0f)
    {
        float limite = VelocidadeMaximaComCarga();
        snprintf(buf, sizeof(buf), "Empurrando %d objeto%s (%d kg)", g_Empurrados, g_Empurrados == 1 ? "" : "s",
                 (int)g_MassaCarga);
        std::string l1 = buf;
        std::string l2 = (limite <= 0.0f) ? "PRESO! As rodas patinam. Desvie para o lado!"
                       : (limite < 7.0f)  ? "O carro quase nao anda. Desvie!"
                       : "Velocidade maxima: " + std::to_string((int)(limite * 3.6f)) + " km/h";
        float largura = cw * (std::max(l1.size(), l2.size()) + 2);
        float y_topo = topo_y0 - 0.4f * lh;
        bool critico = limite < 7.0f;
        UI_Comecar();
        UI_Retangulo(-largura / 2 - 0.006f, y_topo - 2.4f * lh - 0.008f, largura / 2 + 0.006f, y_topo + 0.008f,
                     critico ? glm::vec3(0.70f, 0.15f, 0.12f) : borda);
        UI_Retangulo(-largura / 2, y_topo - 2.4f * lh, largura / 2, y_topo,
                     critico ? glm::vec3(1.0f, 0.86f, 0.82f) : fundo);
        UI_Terminar();
        TextoCentralizado(window, l1, y_topo - 0.9f * lh, 1.0f);
        TextoCentralizado(window, l2, y_topo - 1.9f * lh, 1.0f);
    }

    // --- Cenário (durante a contagem regressiva) ---
    if (g_Fase == FASE_CONTAGEM)
    {
        std::vector<std::string> linhas;
        linhas.push_back(V().descricao);
        if (V().bonus > 0.0f)
            linhas.push_back("Bonus de moedas: +" + std::to_string((int)std::round(100.0f * V().bonus)) + "%");
        linhas.push_back("");
        linhas.push_back("Trocar cenario: 1 sol  2 entardecer  3 noite  4 chuva  5 neblina  6 rush");
        size_t maior = std::string(V().nome).size() * 2;
        for (const std::string& l : linhas)
            maior = std::max(maior, l.size());
        float meia = 0.5f * cw * (maior + 4);
        float y_topo = 0.12f;
        float y_base = y_topo - lh * (2.6f + linhas.size());
        UI_Comecar();
        UI_Retangulo(-meia - 0.008f, y_base - 0.01f, meia + 0.008f, y_topo + 0.01f, borda);
        UI_Retangulo(-meia, y_base, meia, y_topo, fundo);
        UI_Terminar();
        TextoCentralizado(window, V().nome, y_topo - 1.5f * lh, 2.0f);
        for (size_t i = 0; i < linhas.size(); ++i)
            TextoCentralizado(window, linhas[i], y_topo - (3.0f + i) * lh, 1.0f);
    }

    // --- Contagem regressiva e mensagens (texto grande no centro) ---
    std::string grande;
    if (g_Fase == FASE_CONTAGEM)
        grande = std::to_string(std::max(1, (int)std::ceil(TEMPO_CONTAGEM - g_TempoFase)));
    else if (g_TempoMensagem > 0.0f && g_Fase == FASE_CORRENDO)
        grande = g_Mensagem;

    if (!grande.empty())
    {
        float escala = 3.0f;
        float largura = cw * escala * (grande.size() + 1);
        UI_Comecar();
        UI_Retangulo(-largura / 2, 0.25f, largura / 2, 0.25f + lh * escala * 1.1f, fundo);
        UI_Terminar();
        TextoCentralizado(window, grande, 0.25f + 0.3f * lh * escala, escala);
    }

    // --- Tela de resultado ---
    if (g_Fase == FASE_FIM && g_TempoFase > 0.6f)
    {
        std::vector<std::string> linhas;
        linhas.push_back("FIM DO EVENTO BONUS");
        linhas.push_back(g_MotivoFim == 0 ? "Tempo esgotado!" : g_MotivoFim == 1 ? "O carro bateu demais!" : "Corrida encerrada.");
        linhas.push_back("");
        snprintf(buf, sizeof(buf), "Cenario: %s", V().nome);
        linhas.push_back(buf);
        if (g_BonusMoedas > 0)
            snprintf(buf, sizeof(buf), "Moedas coletadas: %d + %d de bonus (carteira: %d)", g_Moedas, g_BonusMoedas, Loja_Moedas());
        else
            snprintf(buf, sizeof(buf), "Moedas coletadas: %d (carteira: %d)", g_Moedas, Loja_Moedas());
        linhas.push_back(buf);
        snprintf(buf, sizeof(buf), "Distancia: %d m", (int)(-g_PosCarro.z));     linhas.push_back(buf);
        snprintf(buf, sizeof(buf), "Batidas: %d", g_Batidas);                    linhas.push_back(buf);
        snprintf(buf, sizeof(buf), "Recorde: %d moedas%s", g_Recorde, g_NovoRecorde ? " (NOVO!)" : "");
        linhas.push_back(buf);
        snprintf(buf, sizeof(buf), "Diversao +%d%%   Humor +%d%%", (int)std::round(100.0f * g_Recompensa),
                 (int)std::round(100.0f * g_RecompensaHumor));
        linhas.push_back(buf);
        linhas.push_back("");
        linhas.push_back("[Enter] voltar para casa");

        size_t maior = 0;
        for (const std::string& l : linhas)
            maior = std::max(maior, l.size());
        float meia_l = 0.5f * cw * (maior + 4);
        float altura = lh * (linhas.size() + 1.5f);
        float y_topo = 0.5f * altura;

        UI_Comecar();
        UI_Retangulo(-meia_l - 0.01f, -y_topo - 0.013f, meia_l + 0.01f, y_topo + 0.013f, borda);
        UI_Retangulo(-meia_l, -y_topo, meia_l, y_topo, fundo);
        UI_Terminar();

        for (size_t i = 0; i < linhas.size(); ++i)
            TextoCentralizado(window, linhas[i], y_topo - (i + 1.4f) * lh, 1.0f);
    }
}
