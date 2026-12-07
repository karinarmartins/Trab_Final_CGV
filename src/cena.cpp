// Montagem e desenho da cena: casa (piso, paredes, portas), jardim e móveis.
//
// Unidades em metros. A casa ocupa x em [-6, 6] e z em [-4, 4], com o piso em
// y = 0. Cômodos:
//   - Sala + cozinha: x em [-6, 1]
//   - Quarto:         x em [ 1, 6], z em [-4, 1]
//   - Banheiro:       x em [ 1, 6], z em [ 1, 4]
// Não há teto, para a câmera poder ver a casa de cima (como no The Sims).
// A porta de entrada fica na parede sul (z = 4) e dá para a calçada. Depois
// da calçada fica a rua (z em [11.6, 17.6]), onde o carro está estacionado.

#include <cmath>
#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "cena.h"
#include "matrices.h"
#include "necessidades.h" // relógio do jogo (ciclo do dia)
#include "corrida.h"      // modelo do carro

std::vector<Movel> g_Moveis;
int  g_MovelDestacado = -1;
bool g_DestaqueValido = true;
bool g_LampadaLigada  = true;
bool g_TVLigada       = false;

// Peças fixas da casa e do jardim (pisos, paredes, calçada, gramado). Montadas
// uma vez em Cena_Inicializar() e usadas tanto para desenhar quanto para colisão.
struct PecaCasa
{
    int  material;
    AABB caixa;
    bool solida; // paredes são obstáculos; pisos, calçada e gramado não
};
static std::vector<PecaCasa> g_PecasCasa;

// Árvores e arbustos: instâncias do mesmo "billboard" (dois planos cruzados
// com a textura de folhagem), em tamanhos diferentes.
struct Planta
{
    glm::vec3 posicao;
    float     altura;
    float     raio_colisao; // tronco/base, para o personagem não atravessar
};
static std::vector<Planta> g_Plantas;

// Portas: giram em torno da dobradiça e abrem sozinhas quando o personagem
// se aproxima (animação baseada em delta t).
struct Porta
{
    glm::vec3 dobradica;
    float     rotacao_base; // porta fechada
    float     sentido;      // +1 ou -1: para que lado abre
    int       eixo_parede;  // 0 = parede no plano x = const, 2 = plano z = const
    float     angulo;       // 0 = fechada, ~pi/2 = aberta
};
static std::vector<Porta> g_Portas;

static const float LARGURA_PORTA = 1.0f;
static const float ALTURA_PORTA  = 2.08f;

// Limites internos da casa (móveis precisam ficar aqui dentro)
static const AABB AREA_INTERNA = { glm::vec3(-6.0f, -1.0f, -4.0f), glm::vec3(6.0f, 10.0f, 4.0f) };

static const float ALTURA_PAREDE = 2.6f;
static const float PI = 3.14159265f;

// Altura do centro da lâmpada da luminária, em coordenadas locais do móvel.
static const float ALTURA_LAMPADA = 1.65f;

static float g_TempoCena = 0.0f; // usado na imagem animada da TV

// ---------------------------------------------------------------------------
// Funções auxiliares de desenho

static void EnviarModelo(const glm::mat4& model, int material, glm::vec3 escala)
{
    glUniformMatrix4fv(g_model_uniform, 1, GL_FALSE, glm::value_ptr(model));
    glUniform1i(g_object_id_uniform, material);
    // A escala é usada no shader para repetir a textura conforme o tamanho
    // real da peça, sem esticar a imagem.
    glUniform3f(g_object_scale_uniform, escala.x, escala.y, escala.z);
}

// Desenha uma caixa que vai de "min" até "max", nas coordenadas do sistema
// definido por "base" (identidade = coordenadas do mundo).
void Cena_DesenharCaixa(const glm::mat4& base, int material, glm::vec3 min, glm::vec3 max)
{
    glm::vec3 tam = max - min;
    // O cubo unitário (cube.obj) tem base em y = 0 e centro em x = z = 0.
    glm::mat4 model = base
                    * Matrix_Translate((min.x + max.x) / 2.0f, min.y, (min.z + max.z) / 2.0f)
                    * Matrix_Scale(tam.x, tam.y, tam.z);
    EnviarModelo(model, material, tam);
    DrawVirtualObject("the_cube");
}

void Cena_DesenharObjeto(const char* nome, const glm::mat4& model, int material)
{
    EnviarModelo(model, material, glm::vec3(1.0f));
    DrawVirtualObject(nome);
}

static void Caixa(const glm::mat4& base, int material, glm::vec3 min, glm::vec3 max)
{
    Cena_DesenharCaixa(base, material, min, max);
}

// Peça fixa: guardada na lista (é desenhada depois, em DesenharCasa)
static void Caixa(int material, glm::vec3 min, glm::vec3 max)
{
    bool solida = (material == MAT_PAREDE_INTERNA || material == MAT_PAREDE_TIJOLO);
    g_PecasCasa.push_back({material, {min, max}, solida});
}

// Parede externa: tijolo por fora e reboco pintado no lado de dentro.
// "dentro" é o eixo (0 = x, 2 = z) e o sentido (+1/-1) que aponta para o
// interior da casa.
static void ParedeExterna(glm::vec3 min, glm::vec3 max, int eixo, float sentido)
{
    Caixa(MAT_PAREDE_TIJOLO, min, max);

    const float e = 0.02f; // espessura do reboco
    glm::vec3 rmin = min, rmax = max;
    if (sentido > 0) { rmin[eixo] = max[eixo];     rmax[eixo] = max[eixo] + e; }
    else             { rmin[eixo] = min[eixo] - e; rmax[eixo] = min[eixo];     }
    Caixa(MAT_PAREDE_INTERNA, rmin, rmax);
}

// ---------------------------------------------------------------------------
// Casa e jardim

static void ConstruirCasa()
{
    g_PecasCasa.clear();
    const float H = ALTURA_PAREDE;

    // Gramado em volta da casa (levemente abaixo do piso para evitar z-fighting)
    Caixa(MAT_GRAMA, glm::vec3(-30.0f, -0.10f, -30.0f), glm::vec3(30.0f, -0.01f, 30.0f));

    // Calçada de pedra: caminho da porta de entrada até a rua e passeio da rua
    Caixa(MAT_PEDRA, glm::vec3(-3.3f,  -0.06f, 4.2f),  glm::vec3(-1.7f, -0.005f, 10.0f));
    Caixa(MAT_PEDRA, glm::vec3(-30.0f, -0.06f, 10.0f), glm::vec3(30.0f, -0.005f, 11.6f));

    // Rua de asfalto depois da calçada, com a faixa central tracejada
    Caixa(MAT_ASFALTO, glm::vec3(-30.0f, -0.06f, 11.6f), glm::vec3(30.0f, -0.007f, 17.6f));
    for (float x = -29.0f; x < 29.0f; x += 4.0f)
        Caixa(MAT_FAIXA, glm::vec3(x, -0.03f, 14.52f), glm::vec3(x + 2.0f, -0.002f, 14.68f));

    // Pisos
    Caixa(MAT_PISO_MADEIRA, glm::vec3(-6.0f, -0.05f, -4.0f), glm::vec3(1.0f, 0.0f, 4.0f)); // sala + cozinha
    Caixa(MAT_PISO_MADEIRA, glm::vec3( 1.0f, -0.05f, -4.0f), glm::vec3(6.0f, 0.0f, 1.0f)); // quarto
    Caixa(MAT_PISO_AZULEJO, glm::vec3( 1.0f, -0.05f,  1.0f), glm::vec3(6.0f, 0.0f, 4.0f)); // banheiro

    // Parede norte (z = -4), com janela na sala em x em [-4, -2]
    ParedeExterna(glm::vec3(-6.2f, 0.0f, -4.2f), glm::vec3(-4.0f, H,    -4.0f), 2, +1);
    ParedeExterna(glm::vec3(-2.0f, 0.0f, -4.2f), glm::vec3( 6.2f, H,    -4.0f), 2, +1);
    ParedeExterna(glm::vec3(-4.0f, 0.0f, -4.2f), glm::vec3(-2.0f, 0.9f, -4.0f), 2, +1); // abaixo da janela
    ParedeExterna(glm::vec3(-4.0f, 2.0f, -4.2f), glm::vec3(-2.0f, H,    -4.0f), 2, +1); // acima da janela

    // Parede sul (z = 4), com a porta de entrada em x em [-3, -2]
    ParedeExterna(glm::vec3(-6.2f, 0.0f, 4.0f), glm::vec3(-3.0f, H, 4.2f), 2, -1);
    ParedeExterna(glm::vec3(-2.0f, 0.0f, 4.0f), glm::vec3( 6.2f, H, 4.2f), 2, -1);
    ParedeExterna(glm::vec3(-3.0f, 2.1f, 4.0f), glm::vec3(-2.0f, H, 4.2f), 2, -1);

    // Paredes oeste (x = -6) e leste (x = 6)
    ParedeExterna(glm::vec3(-6.2f, 0.0f, -4.0f), glm::vec3(-6.0f, H, 4.0f), 0, +1);
    ParedeExterna(glm::vec3( 6.0f, 0.0f, -4.0f), glm::vec3( 6.2f, H, 4.0f), 0, -1);

    // Parede interna x = 1 (separa a sala do quarto e do banheiro), com duas portas
    const float x0 = 0.94f, x1 = 1.06f;
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x0, 0.0f, -4.0f), glm::vec3(x1, H,    -2.6f));
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x0, 2.1f, -2.6f), glm::vec3(x1, H,    -1.6f)); // porta do quarto
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x0, 0.0f, -1.6f), glm::vec3(x1, H,     2.0f));
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x0, 2.1f,  2.0f), glm::vec3(x1, H,     3.0f)); // porta do banheiro
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x0, 0.0f,  3.0f), glm::vec3(x1, H,     4.0f));

    // Parede interna z = 1 (separa o quarto do banheiro)
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x1, 0.0f, 0.94f), glm::vec3(6.0f, H, 1.06f));

    // Portas (a dobradiça fica em um dos lados do vão)
    g_Portas.clear();
    g_Portas.push_back({ glm::vec3(-3.0f, 0.0f,  4.1f),  0.0f,      +1.0f, 2, 0.0f }); // entrada: abre para dentro
    g_Portas.push_back({ glm::vec3( 1.0f, 0.0f, -2.6f), -PI / 2.0f, +1.0f, 0, 0.0f }); // quarto
    g_Portas.push_back({ glm::vec3( 1.0f, 0.0f,  3.0f),  PI / 2.0f, -1.0f, 0, 0.0f }); // banheiro
}

static void ConstruirJardim()
{
    g_Plantas.clear();

    // Arbustos na frente da casa, dos dois lados do caminho
    const float arbustos_x[] = { -5.6f, -4.6f, -0.9f, 0.4f, 1.7f, 3.0f, 4.3f, 5.6f };
    for (float x : arbustos_x)
        g_Plantas.push_back({ glm::vec3(x, 0.0f, 5.0f), 1.8f, 0.3f });

    // Arbustos nas laterais
    for (float z = -3.0f; z <= 3.1f; z += 2.0f)
    {
        g_Plantas.push_back({ glm::vec3(-7.0f, 0.0f, z), 1.8f, 0.3f });
        g_Plantas.push_back({ glm::vec3( 7.0f, 0.0f, z), 1.8f, 0.3f });
    }

    // Árvores
    g_Plantas.push_back({ glm::vec3(-10.0f, 0.0f, -2.0f), 7.0f, 0.4f });
    g_Plantas.push_back({ glm::vec3(  9.5f, 0.0f,  6.5f), 8.0f, 0.4f });
    g_Plantas.push_back({ glm::vec3( -9.0f, 0.0f,  7.5f), 6.5f, 0.4f });
    g_Plantas.push_back({ glm::vec3(  4.0f, 0.0f, -8.0f), 7.5f, 0.4f });
}

bool g_ParedesRecortadas = true;
static glm::vec3 g_PosicaoCamera(0.0f, 10.0f, 0.0f);
static const float ALTURA_RECORTE = 0.3f;

void Cena_DefinirPosicaoCamera(glm::vec3 posicao)
{
    g_PosicaoCamera = posicao;
}

// true se uma parede no plano (eixo = coordenada) está "na frente" da casa,
// isto é, se a câmera e o centro da casa (origem) estão em lados opostos dela.
static bool ParedeNaFrente(int eixo, float coordenada)
{
    if (!g_ParedesRecortadas)
        return false;
    return (g_PosicaoCamera[eixo] - coordenada) * (0.0f - coordenada) < 0.0f;
}

// Caixa da peça como ela aparece na tela. Uma parede na frente da casa é
// recortada (fica baixa). Retorna false se a peça some por completo (ex: o
// pedaço de parede acima de uma porta).
static bool CaixaVisivel(const PecaCasa& p, AABB& caixa)
{
    caixa = p.caixa;
    if (!p.solida)
        return true;

    glm::vec3 c   = (p.caixa.min + p.caixa.max) * 0.5f;
    glm::vec3 tam = p.caixa.max - p.caixa.min;
    int eixo = (tam.x < tam.z) ? 0 : 2; // eixo "fino" define o plano da parede

    if (!ParedeNaFrente(eixo, c[eixo]))
        return true;

    if (caixa.min.y >= ALTURA_RECORTE)
        return false;
    caixa.max.y = std::min(caixa.max.y, ALTURA_RECORTE);
    return true;
}

static void DesenharCasa()
{
    AABB caixa;
    for (const PecaCasa& p : g_PecasCasa)
        if (CaixaVisivel(p, caixa))
            Cena_DesenharCaixa(Matrix_Identity(), p.material, caixa.min, caixa.max);
}

static void DesenharPortas()
{
    for (const Porta& p : g_Portas)
    {
        // A porta some junto com a parede quando esta é recortada
        if (ParedeNaFrente(p.eixo_parede, p.dobradica[p.eixo_parede]))
            continue;

        glm::mat4 M = Matrix_Translate(p.dobradica.x, p.dobradica.y, p.dobradica.z)
                    * Matrix_Rotate_Y(p.rotacao_base + p.sentido * p.angulo);

        // Folha da porta (de x = 0, na dobradiça, até x = LARGURA_PORTA)
        Caixa(M, MAT_MADEIRA, glm::vec3(0.02f, 0.0f, -0.025f), glm::vec3(LARGURA_PORTA - 0.02f, ALTURA_PORTA, 0.025f));

        // Maçanetas dos dois lados (metal com brilho especular: Blinn-Phong)
        for (int lado = -1; lado <= 1; lado += 2)
        {
            float z0 = lado * 0.025f, z1 = lado * 0.07f;
            Caixa(M, MAT_METAL, glm::vec3(0.86f, 0.99f, std::min(z0, z1)), glm::vec3(0.88f, 1.01f, std::max(z0, z1))); // haste
            Caixa(M, MAT_METAL, glm::vec3(0.76f, 0.98f, std::min(z1, z1 - lado * 0.025f)),
                                glm::vec3(0.88f, 1.02f, std::max(z1, z1 - lado * 0.025f)));                           // alavanca
        }
    }
}

static void DesenharPlantas()
{
    for (const Planta& p : g_Plantas)
    {
        // Dois planos cruzados com a textura de folhagem. O fundo azul da
        // imagem é descartado no fragment shader. A árvore ocupa só a parte
        // central da imagem; a base dela fica a ~18% da altura do plano.
        float h = p.altura;
        float w = h;
        glm::mat4 base = Matrix_Translate(p.posicao.x, p.posicao.y - 0.18f * h, p.posicao.z);
        Caixa(base,                              MAT_FOLHAGEM, glm::vec3(-w / 2, 0.0f, -0.002f), glm::vec3(w / 2, h, 0.002f));
        Caixa(base * Matrix_Rotate_Y(PI / 2.0f), MAT_FOLHAGEM, glm::vec3(-w / 2, 0.0f, -0.002f), glm::vec3(w / 2, h, 0.002f));
    }
}

// ---------------------------------------------------------------------------
// Móveis. Cada um é desenhado em coordenadas locais: base no chão (y = 0),
// centrado em x = z = 0 e com a "frente" virada para +z.

static void DesenharMesa(const glm::mat4& M)
{
    Caixa(M, MAT_MADEIRA, glm::vec3(-0.70f, 0.72f, -0.45f), glm::vec3(0.70f, 0.77f, 0.45f)); // tampo
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
        {
            glm::vec3 c(sx * 0.62f, 0.0f, sz * 0.37f);
            Caixa(M, MAT_MADEIRA, c + glm::vec3(-0.03f, 0.0f, -0.03f), c + glm::vec3(0.03f, 0.72f, 0.03f));
        }
}

static void DesenharCadeira(const glm::mat4& M)
{
    Caixa(M, MAT_MADEIRA, glm::vec3(-0.22f, 0.43f, -0.22f), glm::vec3(0.22f, 0.47f, 0.22f)); // assento
    Caixa(M, MAT_MADEIRA, glm::vec3(-0.22f, 0.47f, -0.22f), glm::vec3(0.22f, 0.95f, -0.18f)); // encosto
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
        {
            glm::vec3 c(sx * 0.19f, 0.0f, sz * 0.19f);
            Caixa(M, MAT_MADEIRA, c + glm::vec3(-0.02f, 0.0f, -0.02f), c + glm::vec3(0.02f, 0.43f, 0.02f));
        }
}

static void DesenharSofa(const glm::mat4& M)
{
    Caixa(M, MAT_TECIDO, glm::vec3(-1.00f, 0.00f, -0.42f), glm::vec3( 1.00f, 0.42f,  0.42f)); // assento
    Caixa(M, MAT_TECIDO, glm::vec3(-1.00f, 0.42f, -0.42f), glm::vec3( 1.00f, 0.85f, -0.20f)); // encosto
    Caixa(M, MAT_TECIDO, glm::vec3(-1.00f, 0.42f, -0.20f), glm::vec3(-0.84f, 0.62f,  0.42f)); // braço esq.
    Caixa(M, MAT_TECIDO, glm::vec3( 0.84f, 0.42f, -0.20f), glm::vec3( 1.00f, 0.62f,  0.42f)); // braço dir.
}

static void DesenharCama(const glm::mat4& M)
{
    // Cabeceira em -z
    Caixa(M, MAT_MADEIRA,      glm::vec3(-0.80f, 0.00f, -1.05f), glm::vec3(0.80f, 0.30f,  1.05f)); // estrutura
    Caixa(M, MAT_MADEIRA,      glm::vec3(-0.80f, 0.00f, -1.12f), glm::vec3(0.80f, 1.00f, -1.05f)); // cabeceira
    Caixa(M, MAT_TECIDO,       glm::vec3(-0.75f, 0.30f, -1.00f), glm::vec3(0.75f, 0.50f,  1.00f)); // colchão
    Caixa(M, MAT_TECIDO_CLARO, glm::vec3(-0.65f, 0.50f, -0.95f), glm::vec3(-0.08f, 0.60f, -0.60f)); // travesseiros
    Caixa(M, MAT_TECIDO_CLARO, glm::vec3( 0.08f, 0.50f, -0.95f), glm::vec3( 0.65f, 0.60f, -0.60f));
}

static void DesenharGeladeira(const glm::mat4& M)
{
    Caixa(M, MAT_METAL, glm::vec3(-0.35f, 0.00f, -0.35f), glm::vec3(0.35f, 1.80f, 0.35f));
    Caixa(M, MAT_METAL, glm::vec3( 0.24f, 0.90f,  0.35f), glm::vec3(0.28f, 1.50f, 0.39f)); // puxador
}

static void DesenharBalcao(const glm::mat4& M)
{
    Caixa(M, MAT_MADEIRA,  glm::vec3(-0.90f, 0.00f, -0.30f), glm::vec3(0.90f, 0.85f, 0.30f));
    Caixa(M, MAT_CERAMICA, glm::vec3(-0.92f, 0.85f, -0.32f), glm::vec3(0.92f, 0.90f, 0.32f)); // bancada
}

static void DesenharVasoSanitario(const glm::mat4& M)
{
    Caixa(M, MAT_CERAMICA, glm::vec3(-0.18f, 0.00f, -0.20f), glm::vec3(0.18f, 0.40f,  0.25f)); // base
    Caixa(M, MAT_CERAMICA, glm::vec3(-0.20f, 0.40f, -0.30f), glm::vec3(0.20f, 0.75f, -0.12f)); // caixa d'água
    Caixa(M, MAT_CERAMICA, glm::vec3(-0.19f, 0.40f, -0.12f), glm::vec3(0.19f, 0.43f,  0.27f)); // assento
}

static void DesenharPia(const glm::mat4& M)
{
    Caixa(M, MAT_CERAMICA, glm::vec3(-0.08f, 0.00f, -0.15f), glm::vec3(0.08f, 0.80f, 0.00f)); // coluna
    Caixa(M, MAT_CERAMICA, glm::vec3(-0.30f, 0.80f, -0.25f), glm::vec3(0.30f, 0.90f, 0.15f)); // cuba
    Caixa(M, MAT_METAL,    glm::vec3(-0.02f, 0.90f, -0.22f), glm::vec3(0.02f, 1.02f, -0.18f)); // torneira
    Caixa(M, MAT_METAL,    glm::vec3(-0.02f, 0.98f, -0.18f), glm::vec3(0.02f, 1.02f, -0.06f));
}

static void DesenharLuminaria(const glm::mat4& M)
{
    Caixa(M, MAT_METAL, glm::vec3(-0.15f, 0.00f, -0.15f), glm::vec3(0.15f, 0.03f, 0.15f)); // pé
    Caixa(M, MAT_METAL, glm::vec3(-0.02f, 0.03f, -0.02f), glm::vec3(0.02f, ALTURA_LAMPADA - 0.1f, 0.02f)); // haste

    // Cúpula: esfera (sphere.obj tem raio 1). Apagada = sem brilho próprio.
    glm::mat4 model = M * Matrix_Translate(0.0f, ALTURA_LAMPADA, 0.0f) * Matrix_Scale(0.15f, 0.15f, 0.15f);
    if (!g_LampadaLigada)
        glUniform4f(g_highlight_uniform, 0.25f, 0.22f, 0.18f, 0.7f);
    Cena_DesenharObjeto("the_sphere", model, MAT_LAMPADA);
    glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
}

static void DesenharTelevisao(const glm::mat4& M)
{
    Caixa(M, MAT_MADEIRA, glm::vec3(-0.60f, 0.00f, -0.20f), glm::vec3(0.60f, 0.45f, 0.20f)); // rack
    Caixa(M, MAT_METAL,   glm::vec3(-0.50f, 0.45f, -0.10f), glm::vec3(0.50f, 1.10f, 0.04f)); // aparelho
    Caixa(M, MAT_TELA,    glm::vec3(-0.45f, 0.50f,  0.04f), glm::vec3(0.45f, 1.05f, 0.05f)); // tela
}

static void DesenharEstatua(const glm::mat4& M)
{
    // Ajusta o coelho para ter 0.3 m de altura, com a base em y = 0.
    glm::vec3 bmin, bmax;
    GetVirtualObjectBBox("the_bunny", bmin, bmax);
    float s = 0.3f / (bmax.y - bmin.y);
    glm::mat4 model = M
                    * Matrix_Scale(s, s, s)
                    * Matrix_Translate(-(bmin.x + bmax.x) / 2.0f, -bmin.y, -(bmin.z + bmax.z) / 2.0f);
    Cena_DesenharObjeto("the_bunny", model, MAT_ESTATUA);
}

static glm::mat4 MatrizDoMovel(const Movel& m)
{
    return Matrix_Translate(m.posicao.x, m.posicao.y, m.posicao.z) * Matrix_Rotate_Y(m.rotacao_y);
}

static void DesenharMovel(const Movel& m)
{
    glm::mat4 M = MatrizDoMovel(m);
    switch (m.tipo)
    {
        case MESA:           DesenharMesa(M);          break;
        case CADEIRA:        DesenharCadeira(M);       break;
        case SOFA:           DesenharSofa(M);          break;
        case CAMA:           DesenharCama(M);          break;
        case GELADEIRA:      DesenharGeladeira(M);     break;
        case BALCAO:         DesenharBalcao(M);        break;
        case VASO_SANITARIO: DesenharVasoSanitario(M); break;
        case PIA:            DesenharPia(M);           break;
        case LUMINARIA:      DesenharLuminaria(M);     break;
        case ESTATUA:        DesenharEstatua(M);       break;
        case TELEVISAO:      DesenharTelevisao(M);     break;
        case CARRO:          Corrida_DesenharCarro(M, COR_CARRO_JOGADOR, 0.0f, 0.0f, false); break;
        default: break;
    }
}

// ---------------------------------------------------------------------------

void Cena_Inicializar()
{
    ConstruirCasa();
    ConstruirJardim();

    g_Moveis.clear();

    // Sala de jantar: mesa com três cadeiras (instâncias do mesmo móvel)
    g_Moveis.push_back({MESA,    glm::vec3(-3.5f, 0.0f, 2.0f),  0.0f});
    g_Moveis.push_back({CADEIRA, glm::vec3(-3.5f, 0.0f, 1.35f), 0.0f});
    g_Moveis.push_back({CADEIRA, glm::vec3(-3.5f, 0.0f, 2.65f), PI});
    g_Moveis.push_back({CADEIRA, glm::vec3(-4.45f, 0.0f, 2.0f), PI / 2.0f});
    g_Moveis.push_back({ESTATUA, glm::vec3(-3.5f, 0.77f, 2.0f), 0.4f}); // em cima da mesa

    // Sala de estar: sofá de frente para a TV
    g_Moveis.push_back({SOFA,      glm::vec3(-3.0f, 0.0f, -3.45f), 0.0f});
    g_Moveis.push_back({TELEVISAO, glm::vec3(-3.0f, 0.0f, -1.3f),  PI});
    g_Moveis.push_back({LUMINARIA, glm::vec3(-5.5f, 0.0f, -3.5f),  0.0f});

    // Cozinha
    g_Moveis.push_back({BALCAO,    glm::vec3(-0.9f, 0.0f, -3.68f), 0.0f});
    g_Moveis.push_back({GELADEIRA, glm::vec3( 0.4f, 0.0f, -3.55f), 0.0f});

    // Quarto
    g_Moveis.push_back({CAMA, glm::vec3(4.5f, 0.0f, -2.85f), 0.0f});

    // Banheiro
    g_Moveis.push_back({VASO_SANITARIO, glm::vec3(5.45f, 0.0f, 3.0f),  -PI / 2.0f});
    g_Moveis.push_back({PIA,            glm::vec3(3.0f,  0.0f, 3.85f), PI});

    // Carro estacionado na rua, na faixa perto da calçada, de frente para +x.
    // A porta do motorista (lado +x do modelo) fica virada para a casa.
    g_Moveis.push_back({CARRO, glm::vec3(-6.5f, 0.0f, 13.1f), PI / 2.0f});
}

void Cena_Atualizar(float dt, glm::vec3 posicao_personagem)
{
    g_TempoCena += dt;

    for (Porta& p : g_Portas)
    {
        // Centro do vão da porta (fechada)
        glm::vec3 dir(std::cos(p.rotacao_base), 0.0f, -std::sin(p.rotacao_base));
        glm::vec3 centro = p.dobradica + dir * (LARGURA_PORTA / 2.0f);
        glm::vec3 d = posicao_personagem - centro;
        d.y = 0.0f;

        // Abre se o personagem está perto; a velocidade depende de dt
        float alvo = (glm::length(d) < 1.4f) ? PI * 0.48f : 0.0f;
        p.angulo += (alvo - p.angulo) * std::min(1.0f, 4.0f * dt);
    }
}

glm::vec3 Cena_PosicaoLampada()
{
    for (const Movel& m : g_Moveis)
        if (m.tipo == LUMINARIA)
        {
            glm::vec4 p = MatrizDoMovel(m) * glm::vec4(0.0f, ALTURA_LAMPADA, 0.0f, 1.0f);
            return glm::vec3(p.x, p.y, p.z);
        }
    return glm::vec3(0.0f, -100.0f, 0.0f); // sem luminária: luz longe da casa
}

// ---------------------------------------------------------------------------
// Ciclo do dia: a posição e a cor do sol, a luz ambiente e o céu dependem da
// hora do relógio do jogo (que avança com delta t, veja necessidades.cpp).

static float HoraDoDia()
{
    return Relogio_Hora() + Relogio_Minuto() / 60.0f;
}

// Elevação do sol: -1 (meia-noite) a 1 (meio-dia); > 0 entre 6h e 18h
static float ElevacaoSol()
{
    return std::sin((HoraDoDia() - 6.0f) / 12.0f * PI);
}

static float Suave(float a, float b, float x)
{
    float t = std::max(0.0f, std::min(1.0f, (x - a) / (b - a)));
    return t * t * (3.0f - 2.0f * t);
}

glm::vec3 Cena_CorCeu()
{
    float e = ElevacaoSol();
    glm::vec3 noite(0.02f, 0.03f, 0.08f);
    glm::vec3 dia(0.55f, 0.75f, 0.95f);
    glm::vec3 por_do_sol(0.95f, 0.55f, 0.35f);

    glm::vec3 cor = glm::mix(noite, dia, Suave(-0.15f, 0.35f, e));
    float laranja = std::max(0.0f, 1.0f - std::fabs(e) / 0.25f); // perto do horizonte
    return glm::mix(cor, por_do_sol, 0.6f * laranja);
}

static void EnviarIluminacao()
{
    float e = ElevacaoSol();
    float a = (HoraDoDia() - 6.0f) / 12.0f * PI; // 0 ao nascer, pi ao pôr do sol

    glm::vec3 direcao, cor;
    if (e > -0.05f)
    {
        // Sol: nasce a leste (+x) e se põe a oeste (-x)
        direcao = glm::vec3(std::cos(a), std::max(e, 0.05f), -0.45f);
        glm::vec3 branco(1.0f, 0.95f, 0.85f), laranja(1.0f, 0.55f, 0.30f);
        cor = glm::mix(laranja, branco, Suave(0.0f, 0.4f, e)) * Suave(-0.05f, 0.12f, e);
    }
    else
    {
        // Lua: luz fraca e azulada
        direcao = glm::vec3(0.3f, 1.0f, 0.4f);
        cor = glm::vec3(0.10f, 0.12f, 0.22f);
    }

    glm::vec3 ambiente = glm::mix(glm::vec3(0.06f, 0.07f, 0.12f), glm::vec3(0.22f, 0.24f, 0.28f), Suave(-0.15f, 0.3f, e));

    // A lâmpada brilha mais à noite (quando faz mais diferença)
    glm::vec3 lampada(0.0f);
    if (g_LampadaLigada)
        lampada = glm::vec3(1.0f, 0.75f, 0.45f) * (e > 0.0f ? 1.0f : 2.2f);

    glm::vec3 pos_lampada = Cena_PosicaoLampada();

    glUniform4f(g_sun_direction_uniform, direcao.x, direcao.y, direcao.z, 0.0f);
    glUniform3f(g_sun_color_uniform, cor.x, cor.y, cor.z);
    glUniform3f(g_ambient_color_uniform, ambiente.x, ambiente.y, ambiente.z);
    glUniform4f(g_lamp_position_uniform, pos_lampada.x, pos_lampada.y, pos_lampada.z, 1.0f);
    glUniform3f(g_lamp_color_uniform, lampada.x, lampada.y, lampada.z);
    glUniform1f(g_time_uniform, g_TempoCena);
    glUniform1i(g_tv_on_uniform, g_TVLigada ? 1 : 0);
}

void Cena_Desenhar()
{
    EnviarIluminacao();

    DesenharCasa();
    DesenharPortas();
    DesenharPlantas();

    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        // Destaque do móvel selecionado no modo decoração
        if ((int)i == g_MovelDestacado)
        {
            if (g_DestaqueValido) glUniform4f(g_highlight_uniform, 0.2f, 1.0f, 0.3f, 0.35f);
            else                  glUniform4f(g_highlight_uniform, 1.0f, 0.15f, 0.1f, 0.5f);
        }
        DesenharMovel(g_Moveis[i]);
        glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
    }
}

// ---------------------------------------------------------------------------
// Interação: onde o personagem fica para usar cada móvel (coordenadas locais
// do móvel; a frente do móvel é +z). "rotacao" é relativa ao móvel: 0 = o
// personagem olha para +z, pi = olha para o móvel (-z).

InfoInteracao Cena_InfoInteracao(int indice)
{
    const Movel& m = g_Moveis[indice];
    glm::vec3 aprox(0.0f, 0.0f, 0.8f), pose(0.0f, 0.0f, 0.8f);
    float rot = PI;

    switch (m.tipo)
    {
        case GELADEIRA:      aprox = pose = glm::vec3(0.0f, 0.0f, 0.85f); rot = PI; break;
        case PIA:            aprox = pose = glm::vec3(0.0f, 0.0f, 0.55f); rot = PI; break;
        case TELEVISAO:      aprox = pose = glm::vec3(0.0f, 0.0f, 0.75f); rot = PI; break;
        case LUMINARIA:      aprox = pose = glm::vec3(0.0f, 0.0f, 0.50f); rot = PI; break;
        case BALCAO:         aprox = pose = glm::vec3(0.0f, 0.0f, 0.70f); rot = PI; break;
        case CADEIRA:        aprox = glm::vec3(0.0f, 0.0f, 0.60f);  pose = glm::vec3(0.0f, 0.0f, -0.02f); rot = 0.0f; break;
        case SOFA:           aprox = glm::vec3(0.0f, 0.0f, 0.85f);  pose = glm::vec3(0.0f, 0.0f,  0.02f); rot = 0.0f; break;
        case VASO_SANITARIO: aprox = glm::vec3(0.0f, 0.0f, 0.65f);  pose = glm::vec3(0.0f, 0.0f,  0.02f); rot = 0.0f; break;
        case CAMA:           aprox = glm::vec3(0.0f, 0.0f, 1.45f);  pose = glm::vec3(0.0f, 0.50f, 0.85f); rot = 0.0f; break;
        case CARRO:          aprox = pose = glm::vec3(1.35f, 0.0f, 0.3f); rot = -PI / 2.0f; break; // porta do motorista
        default: break;
    }

    glm::mat4 M = MatrizDoMovel(m);
    InfoInteracao info;
    info.aproximacao = glm::vec3(M * glm::vec4(aprox, 1.0f));
    info.pose        = glm::vec3(M * glm::vec4(pose, 1.0f));
    info.aproximacao.y = 0.0f;
    info.rotacao     = m.rotacao_y + rot;
    return info;
}

// ---------------------------------------------------------------------------
// Colisão

// Caixa de cada tipo de móvel em coordenadas locais (mesmas medidas usadas
// nas funções Desenhar*() acima).
static AABB AABBLocal(TipoMovel tipo)
{
    switch (tipo)
    {
        case MESA:           return { glm::vec3(-0.70f, 0.0f, -0.45f), glm::vec3(0.70f, 0.77f, 0.45f) };
        case CADEIRA:        return { glm::vec3(-0.22f, 0.0f, -0.22f), glm::vec3(0.22f, 0.95f, 0.22f) };
        case SOFA:           return { glm::vec3(-1.00f, 0.0f, -0.42f), glm::vec3(1.00f, 0.85f, 0.42f) };
        case CAMA:           return { glm::vec3(-0.80f, 0.0f, -1.12f), glm::vec3(0.80f, 1.00f, 1.05f) };
        case GELADEIRA:      return { glm::vec3(-0.35f, 0.0f, -0.35f), glm::vec3(0.35f, 1.80f, 0.39f) };
        case BALCAO:         return { glm::vec3(-0.92f, 0.0f, -0.32f), glm::vec3(0.92f, 0.90f, 0.32f) };
        case VASO_SANITARIO: return { glm::vec3(-0.20f, 0.0f, -0.30f), glm::vec3(0.20f, 0.75f, 0.27f) };
        case PIA:            return { glm::vec3(-0.30f, 0.0f, -0.25f), glm::vec3(0.30f, 1.02f, 0.15f) };
        case LUMINARIA:      return { glm::vec3(-0.15f, 0.0f, -0.15f), glm::vec3(0.15f, 1.80f, 0.15f) };
        case ESTATUA:        return { glm::vec3(-0.12f, 0.0f, -0.12f), glm::vec3(0.12f, 0.30f, 0.12f) };
        case TELEVISAO:      return { glm::vec3(-0.60f, 0.0f, -0.20f), glm::vec3(0.60f, 1.10f, 0.20f) };
        case CARRO:          return { glm::vec3(-1.00f, 0.0f, -2.08f), glm::vec3(1.00f, 1.45f, 2.08f) };
        default:             return { glm::vec3(-0.25f, 0.0f, -0.25f), glm::vec3(0.25f, 0.50f, 0.25f) };
    }
}

AABB Cena_AABBDoMovel(const Movel& m)
{
    // Transformamos os 8 cantos da caixa local e pegamos a caixa alinhada aos
    // eixos que contém todos eles (funciona para qualquer ângulo de rotação).
    AABB local = AABBLocal(m.tipo);
    glm::mat4 M = MatrizDoMovel(m);
    AABB res = { glm::vec3(1e30f), glm::vec3(-1e30f) };
    for (int i = 0; i < 8; ++i)
    {
        glm::vec4 c((i & 1) ? local.max.x : local.min.x,
                    (i & 2) ? local.max.y : local.min.y,
                    (i & 4) ? local.max.z : local.min.z, 1.0f);
        glm::vec4 w = M * c;
        res.min = glm::min(res.min, glm::vec3(w));
        res.max = glm::max(res.max, glm::vec3(w));
    }
    return res;
}

bool Cena_EsferaColide(glm::vec3 centro, float raio, int ignorar)
{
    for (const PecaCasa& p : g_PecasCasa)
        if (p.solida && Intersecao_Esfera_AABB(centro, raio, p.caixa))
            return true;

    for (const Planta& p : g_Plantas)
    {
        AABB base = { p.posicao - glm::vec3(p.raio_colisao, 0.0f, p.raio_colisao),
                      p.posicao + glm::vec3(p.raio_colisao, p.altura, p.raio_colisao) };
        if (Intersecao_Esfera_AABB(centro, raio, base))
            return true;
    }

    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        if ((int)i == ignorar || g_Moveis[i].tipo == ESTATUA)
            continue;
        if (Intersecao_Esfera_AABB(centro, raio, Cena_AABBDoMovel(g_Moveis[i])))
            return true;
    }
    return false;
}

bool Cena_PosicaoValida(int indice)
{
    const Movel& m = g_Moveis[indice];
    if (m.tipo == ESTATUA)
        return true; // a estátua é apoiada em cima de outros móveis

    // Encolhemos um pouco a caixa, para que encostar em algo seja permitido.
    AABB a = Cena_AABBDoMovel(m);
    a.min += glm::vec3(0.01f);
    a.max -= glm::vec3(0.01f);

    // Precisa estar dentro da casa
    if (a.min.x < AREA_INTERNA.min.x || a.max.x > AREA_INTERNA.max.x ||
        a.min.z < AREA_INTERNA.min.z || a.max.z > AREA_INTERNA.max.z)
        return false;

    for (const PecaCasa& p : g_PecasCasa)
        if (p.solida && Intersecao_AABB_AABB(a, p.caixa))
            return false;

    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        if ((int)i == indice || g_Moveis[i].tipo == ESTATUA)
            continue;
        if (Intersecao_AABB_AABB(a, Cena_AABBDoMovel(g_Moveis[i])))
            return false;
    }
    return true;
}

float Cena_AlturaApoio(float x, float z, int ignorar)
{
    float altura = 0.0f;
    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        if ((int)i == ignorar || g_Moveis[i].tipo == ESTATUA || g_Moveis[i].tipo == LUMINARIA)
            continue;
        AABB c = Cena_AABBDoMovel(g_Moveis[i]);
        if (Intersecao_PontoXZ_AABB(x, z, c))
            altura = std::max(altura, c.max.y);
    }
    return altura;
}

int Cena_MovelAtingido(const Raio& r)
{
    int   melhor   = -1;
    float melhor_t = 1e30f;
    float t;

    for (size_t i = 0; i < g_Moveis.size(); ++i)
        if (Intersecao_Raio_AABB(r, Cena_AABBDoMovel(g_Moveis[i]), t) && t < melhor_t)
        {
            melhor   = (int)i;
            melhor_t = t;
        }

    // Uma parede mais próxima da câmera "esconde" o móvel (paredes
    // recortadas usam a altura que aparece na tela)
    AABB caixa;
    for (const PecaCasa& p : g_PecasCasa)
        if (p.solida && CaixaVisivel(p, caixa) && Intersecao_Raio_AABB(r, caixa, t) && t < melhor_t)
            return -1;

    return melhor;
}

float Cena_DistanciaAteParede(const Raio& r, float max_dist)
{
    float melhor = max_dist;
    float t;
    for (const PecaCasa& p : g_PecasCasa)
        if (p.solida && Intersecao_Raio_AABB(r, p.caixa, t) && t < melhor)
            melhor = t;
    return melhor;
}
