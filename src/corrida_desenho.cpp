// Corrida: desenho da estrada, do cenário, dos carros e da interface.
// A lógica (geração, física, trânsito) está em corrida.cpp. Veja corrida.h.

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

// ---------------------------------------------------------------------------
// Auxiliares de desenho

// Cor (sRGB) usada pelos materiais com base_color (MAT_LATARIA, MAT_PINTURA,
// MAT_VIDRO e os texturizados da corrida, que multiplicam a cor pela textura,
// como MAT_PLASTICO e MAT_ACO). O shader faz a
// correção gamma no final, então convertemos para o espaço linear.
void Cor(glm::vec3 c)
{
    glm::vec3 l = glm::pow(c, glm::vec3(2.2f));
    glUniform3f(g_base_color_uniform, l.r, l.g, l.b);
}

// Peças que emitem luz própria (faróis, lanternas): material MAT_UI com a
// cor no uniform "highlight".
void Brilho(glm::vec3 c)
{
    glm::vec3 l = glm::pow(c, glm::vec3(2.2f));
    glUniform4f(g_highlight_uniform, l.r, l.g, l.b, 1.0f);
}

void SemBrilho()
{
    glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
}

void Caixa(const glm::mat4& M, int material, glm::vec3 a, glm::vec3 b)
{
    Cena_DesenharCaixa(M, material, glm::min(a, b), glm::max(a, b));
}

float Suave(float t)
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

ParametrosCeu Corrida_ParametrosCeu()
{
    // Panorama de cada cenário, girado para o sol pintado na foto ficar na
    // direção do sol do cenário (mesma conta de Cena_ParametrosCeu)
    const float U_SOL_DIA = 0.499f, U_SOL_ENTARDECER = 0.500f;
    glm::vec3 d = V().dir_sol;
    float volta_sol = std::atan2(d.z, d.x) / (2.0f * PI);

    ParametrosCeu c;
    c.pesos = V().noite ? glm::vec3(0.0f, 0.0f, 1.0f)
            : (g_Variacao == VAR_ENTARDECER) ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    c.giros     = glm::vec3(U_SOL_DIA - volta_sol, U_SOL_ENTARDECER - volta_sol, 0.3f);
    c.horizonte = Corrida_CorCeu();
    // Chuva e neblina: o céu quase some na névoa
    c.nevoa = V().chuva ? 0.7f : (g_Variacao == VAR_NEBLINA) ? 0.93f : 0.0f;
    return c;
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
    glUniform1f(glGetUniformLocation(g_GpuProgramID, "pista_molhada"), v.chuva ? 1.0f : 0.0f);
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

