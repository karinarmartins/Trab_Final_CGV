#ifndef _CORRIDA_INTERNO_H
#define _CORRIDA_INTERNO_H

// Partes da corrida compartilhadas entre corrida.cpp (lógica: geração da
// pista, física, trânsito) e corrida_desenho.cpp (desenho e interface).
// Só esses dois arquivos incluem este header; o resto do jogo usa corrida.h.

#include <string>
#include <vector>
#include <glm/glm.hpp>
#include "collisions.h"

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

extern bool  g_Ativa;
extern Fase  g_Fase;
extern float g_TempoFase;  // segundos desde o início da fase atual
extern float g_TempoTotal;  // segundos desde o início do evento
extern float g_TempoCorrida;  // segundos de corrida (sem a contagem)

// Carro do jogador
extern glm::vec3 g_PosCarro;
extern float     g_Vel;  // m/s, no sentido -z
extern float     g_VelLateral;  // m/s, no eixo x
extern float     g_GiroRodas;
extern bool      g_Freando;

extern int   g_Vidas, g_Moedas, g_Batidas;
extern float g_Invulneravel;  // segundos sem levar dano depois de uma batida
extern float g_Tremor;  // intensidade do tremor da câmera (batida)
extern float g_ProximaLinha;  // z da próxima linha de obstáculos a ser gerada

extern std::vector<Obstaculo> g_Obstaculos;
extern std::vector<Moeda>     g_ListaMoedas;

extern unsigned g_Semente;
extern int      g_Recorde;
extern bool     g_NovoRecorde;
extern float    g_Recompensa;  // Diversão ganha
extern float    g_RecompensaHumor;  // bônus de humor ganho
extern int      g_MotivoFim;  // 0 = tempo, 1 = bateu demais, 2 = abandonou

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

extern int g_Variacao;
extern int g_UltimaVariacao;
extern int g_BonusMoedas;  // moedas extras do cenário (no fim)

inline const InfoVariacao& V() { return VARIACOES[g_Variacao]; } // cenário atual

// --- Destroços empurrados pelo carro ------------------------------------------
// Empurrar coisas pelo asfalto custa força: cada objeto arrastado resiste
// com o atrito dele (mu * m * g). O motor tem potência limitada (P = F * v),
// então quanto maior a resistência, menor a velocidade possível. E os pneus
// só conseguem empurrar até o limite da aderência deles: acima disso as rodas
// patinam e o carro para.
static const float POTENCIA_MOTOR = 60000.0f; // W
static const float TRACAO_MAXIMA  = 17500.0f; // N (~ 0.9 * massa * g)
extern float g_Carga;  // força de atrito dos destroços empurrados (N), suavizada
extern float g_MassaCarga;  // massa empurrada (kg), suavizada
extern int   g_Empurrados;  // quantos objetos estão na frente do carro

extern std::string g_Mensagem;
extern float       g_TempoMensagem;

// Câmera
extern glm::vec3 g_CamPos, g_CamAlvo;

// Hash determinístico: o mesmo bloco da estrada sempre tem o mesmo cenário
inline float Hash(int k, int sal)
{
    unsigned h = (unsigned)k * 374761393u + (unsigned)sal * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xFFFFFFu) / 16777216.0f;
}

// --- Funções da lógica usadas pelo desenho (corrida.cpp) ---------------------
glm::mat4 MatrizObstaculo(const Obstaculo& o);
float     VelocidadeMaximaComCarga();

// --- Auxiliares de desenho usados pela lógica (corrida_desenho.cpp) ----------
void  Cor(glm::vec3 c);     // cor base (sRGB) dos materiais tingidos
void  Brilho(glm::vec3 c);  // luz própria (faróis, lanternas)
void  SemBrilho();
void  Caixa(const glm::mat4& M, int material, glm::vec3 a, glm::vec3 b);
float Suave(float t);       // smoothstep de 0 a 1

#endif // _CORRIDA_INTERNO_H
