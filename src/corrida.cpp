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
#include "particulas.h"

#include <GLFW/glfw3.h>

// Definida em textrendering.cpp
void TextRendering_PrintString(GLFWwindow* window, const std::string& str, float x, float y, float scale);
extern GLuint g_GpuProgramID;

#include "corrida_interno.h"

// --- Estado da corrida (declarado em corrida_interno.h) --------------------

bool  g_Ativa = false;
Fase  g_Fase;
float g_TempoFase;    // segundos desde o início da fase atual
float g_TempoTotal;   // segundos desde o início do evento
float g_TempoCorrida; // segundos de corrida (sem a contagem)
glm::vec3 g_PosCarro;
float     g_Vel;        // m/s, no sentido -z
float     g_VelLateral; // m/s, no eixo x
float     g_GiroRodas;
bool      g_Freando;
int   g_Vidas, g_Moedas, g_Batidas;
float g_Invulneravel; // segundos sem levar dano depois de uma batida
float g_Tremor;       // intensidade do tremor da câmera (batida)
float g_ProximaLinha; // z da próxima linha de obstáculos a ser gerada
std::vector<Obstaculo> g_Obstaculos;
std::vector<Moeda>     g_ListaMoedas;
unsigned g_Semente = 12345u;
int      g_Recorde = 0;
bool     g_NovoRecorde;
float    g_Recompensa;      // Diversão ganha
float    g_RecompensaHumor; // bônus de humor ganho
int      g_MotivoFim; // 0 = tempo, 1 = bateu demais, 2 = abandonou
int g_Variacao        = VAR_TARDE;
int g_UltimaVariacao  = -1;
int g_BonusMoedas     = 0;    // moedas extras do cenário (no fim)
float g_Carga       = 0.0f; // força de atrito dos destroços empurrados (N), suavizada
float g_MassaCarga  = 0.0f; // massa empurrada (kg), suavizada
int   g_Empurrados  = 0;    // quantos objetos estão na frente do carro
std::string g_Mensagem;
float       g_TempoMensagem = 0.0f;
glm::vec3 g_CamPos, g_CamAlvo;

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
glm::mat4 MatrizObstaculo(const Obstaculo& o)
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
    Particulas_Limpar();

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
        {
            g_Ativa = false;
            Particulas_Limpar(); // a casa não herda a fumaça da estrada
        }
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

            // Faíscas e fumaça no ponto da batida (na frente do carro). Elas
            // saem com parte da velocidade do carro e ficam para trás.
            glm::vec3 batida = g_PosCarro + glm::vec3(0.0f, 0.7f, -2.2f); // para-choque
            float forca = std::min(1.0f, Massa(o.tipo) / 60.0f + 0.3f); // cone: poucas; carro: muitas
            Particulas_Emitir(PART_FAISCA, batida, glm::vec3(0.0f, 3.0f, -0.7f * g_Vel), 4.0f, (int)(50 * forca));
            Particulas_Emitir(PART_FUMACA, batida, glm::vec3(0.0f, 0.8f, -0.45f * g_Vel), 1.5f, (int)(16 * forca));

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
float VelocidadeMaximaComCarga()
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

    // Partículas contínuas (baseadas em dt: tantas por segundo)
    static float acumulado_pneu = 0.0f, acumulado_chuva = 0.0f;
    if (patinando) // fumaça saindo das rodas de trás
    {
        acumulado_pneu += 40.0f * dt;
        for (; acumulado_pneu >= 1.0f; acumulado_pneu -= 1.0f)
        {
            float lado = (Aleatorio() < 0.5f) ? -0.86f : 0.86f;
            Particulas_Emitir(PART_FUMACA, g_PosCarro + glm::vec3(lado, 0.2f, 1.3f), glm::vec3(0.0f, 0.4f, 1.2f), 0.6f, 1);
        }
    }
    if (V().chuva) // gotas batendo na pista à frente do carro
    {
        acumulado_chuva += 90.0f * dt;
        for (; acumulado_chuva >= 1.0f; acumulado_chuva -= 1.0f)
        {
            glm::vec3 p(MEIA_PISTA * (2.0f * Aleatorio() - 1.0f), 0.02f, g_PosCarro.z - 3.0f - 30.0f * Aleatorio());
            Particulas_Emitir(PART_RESPINGO, p, glm::vec3(0.0f, 1.6f, 0.0f), 0.7f, 1);
        }
    }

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

