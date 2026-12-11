// Montagem e desenho da cena: casa (piso, paredes, portas), jardim e móveis.
//
// Unidades em metros. A casa ocupa x em [-6, 6] e z em [-4, 4], com o piso em
// y = 0. Cômodos:
//   - Sala + cozinha: x em [-6, 1]
//   - Quarto:         x em [ 1, 6], z em [-4, 1]
//   - Banheiro:       x em [ 1, 6], z em [ 1, 4]
// Não há teto, para a câmera poder ver a casa de cima (como no The Sims).
// A porta de entrada fica na parede sul (z = 4) e dá para a calçada.

#include <cmath>
#include <cstdio>
#include <algorithm>
#include <string>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "cena.h"
#include "matrices.h"
#include "necessidades.h" // relógio do jogo (ciclo do dia)
#include "corrida.h"      // modelo do carro
#include "cenario.h"      // casas vizinhas, árvores 3D, cercas...

std::vector<Movel> g_Moveis;
static unsigned g_VersaoCenario = 0; // muda a cada Cena_Inicializar (veja Cena_VersaoCenario)
int  g_MovelDestacado = -1;
bool g_DestaqueValido = true;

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

// Postes de iluminação na calçada: acendem ao anoitecer (cada um com um
// pequeno atraso) e iluminam a rua e o jardim (luzes pontuais)
struct Poste
{
    glm::vec3 base;
    float     atraso; // em unidades de elevação do sol (0 a 0.04)
};
static std::vector<Poste> g_Postes;
static const float ALTURA_POSTE  = 5.5f;
static const float BRACO_POSTE   = 1.6f; // o braço aponta para a rua (+z)
static const float FORCA_POSTE   = 14.0f; // intensidade da luz (luminária = 1)

// Portas: giram em torno da dobradiça e abrem sozinhas quando o personagem
// se aproxima (animação baseada em delta t).
struct Porta
{
    glm::vec3 dobradica;
    float     rotacao_base; // porta fechada
    float     sentido;      // +1 ou -1: para que lado abre
    int       eixo_parede;  // 0 = parede no plano x = const, 2 = plano z = const
    float     angulo;       // 0 = fechada, ~pi/2 = aberta
    float     angulo_max;   // até onde a folha abre sem bater em um móvel
};
static std::vector<Porta> g_Portas;

static const float LARGURA_PORTA = 1.0f;
static const float ALTURA_PORTA  = 2.08f;
static const float PI_PORTA      = 3.14159265f;
static const float ANGULO_ABERTA = PI_PORTA * 0.48f; // porta totalmente aberta
// Ângulo mínimo para o personagem passar: a folha aberta a um ângulo a ocupa
// cos(a) * LARGURA_PORTA do vão; sobram ~0.55 m livres a partir de ~63 graus.
static const float ANGULO_PASSAGEM = 1.1f;

// Limites internos da casa (móveis precisam ficar aqui dentro)
static const AABB AREA_INTERNA = { glm::vec3(-6.0f, -1.0f, -4.0f), glm::vec3(6.0f, 10.0f, 4.0f) };

static const float ALTURA_PAREDE = 2.6f;
static const float PI = 3.14159265f;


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

// true durante o passo do mapa de sombra (veja Cena_DefinirPassoSombra)
static bool g_PassoSombra = false;

void Cena_DefinirPassoSombra(bool passo)
{
    g_PassoSombra = passo;
}

bool Cena_PassoSombra()
{
    return g_PassoSombra;
}

void Cena_DesenharSombra(float x, float z, float rx, float rz)
{
    // O disco é só um efeito na tela: não deve fazer sombra no mapa do sol
    if (g_PassoSombra)
        return;

    // Esfera bem achatada, 6 mm acima do piso. Desenhada com transparência
    // (blending) e sem escrever no Z-buffer, para não esconder nada.
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glm::mat4 model = Matrix_Translate(x, 0.006f, z) * Matrix_Scale(rx, 0.001f, rz);
    Cena_DesenharObjeto("the_sphere", model, MAT_SOMBRA);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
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
    // (vai até 120 m: a névoa cobre tudo a partir de 70 m, então a borda do
    // chão nunca aparece)
    Caixa(MAT_GRAMA, glm::vec3(-120.0f, -0.10f, -120.0f), glm::vec3(120.0f, -0.01f, 120.0f));

    // Calçada de pedra: caminho da porta de entrada até a rua e passeio da rua
    Caixa(MAT_PEDRA, glm::vec3(-3.3f,  -0.06f, 4.2f),  glm::vec3(-1.7f, -0.005f, 10.0f));
    Caixa(MAT_PEDRA, glm::vec3(-120.0f, -0.06f, 10.0f), glm::vec3(120.0f, -0.005f, 11.6f));

    // Rua de asfalto depois da calçada, com a faixa central tracejada. O
    // carro do personagem fica estacionado nela (evento bônus).
    Caixa(MAT_ASFALTO, glm::vec3(-120.0f, -0.06f, 11.6f), glm::vec3(120.0f, -0.007f, 17.6f));
    for (float x = -119.0f; x < 119.0f; x += 4.0f)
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
    g_Portas.push_back({ glm::vec3(-3.0f, 0.0f,  4.1f),  0.0f,      +1.0f, 2, 0.0f, ANGULO_ABERTA }); // entrada: abre para dentro
    g_Portas.push_back({ glm::vec3( 1.0f, 0.0f, -2.6f), -PI / 2.0f, +1.0f, 0, 0.0f, ANGULO_ABERTA }); // quarto
    g_Portas.push_back({ glm::vec3( 1.0f, 0.0f,  3.0f),  PI / 2.0f, -1.0f, 0, 0.0f, ANGULO_ABERTA }); // banheiro
}

static void ConstruirJardim()
{
    g_Plantas.clear();

    // Postes na calçada da rua (longe do caminho da porta e do carro)
    g_Postes.clear();
    const float postes_x[]      = { -18.0f, -10.0f, 2.0f, 10.0f, 18.0f };
    const float postes_atraso[] = { 0.012f, 0.0f, 0.03f, 0.008f, 0.022f };
    for (int i = 0; i < 5; ++i)
        g_Postes.push_back({ glm::vec3(postes_x[i], 0.0f, 10.35f), postes_atraso[i] });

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

static glm::mat4 g_MatrizVisao(1.0f);
static bool      g_TemMatrizVisao = false;
static glm::vec3 g_FocoCamera(0.0f);
static bool      g_TemFoco = false;

void Cena_DefinirFocoCamera(glm::vec3 foco)
{
    g_FocoCamera = foco;
    g_TemFoco = true;
}

// true se a caixa está entre a câmera e o ponto que ela olha (ou se a
// câmera está dentro dela): o objeto taparia a vista
static bool TapaAVista(const AABB& c)
{
    if (!g_TemFoco || g_PassoSombra) // para o sol, nada é escondido
        return false;
    glm::vec3 d = g_FocoCamera - g_PosicaoCamera;
    float dist = glm::length(d);
    if (dist < 1e-3f)
        return false;
    AABB folga = { c.min - glm::vec3(0.3f), c.max + glm::vec3(0.3f) };
    const glm::vec3& p = g_PosicaoCamera;
    if (p.x > folga.min.x && p.x < folga.max.x && p.y > folga.min.y && p.y < folga.max.y &&
        p.z > folga.min.z && p.z < folga.max.z)
        return true; // câmera dentro do objeto
    Raio r = { p, d / dist };
    float t;
    // Só conta se o objeto está antes do foco (com 2 m de folga, para não
    // sumir com o que está bem no ponto que o jogador olha)
    return Intersecao_Raio_AABB(r, folga, t) && t < dist - 2.0f;
}

void Cena_DefinirMatrizVisao(const glm::mat4& projecao_view)
{
    g_MatrizVisao = projecao_view;
    g_TemMatrizVisao = true;
}

// Frustum culling: os 8 cantos da caixa vão para o espaço de recorte (clip
// space). Um ponto está dentro do frustum se -w <= x, y, z <= w. Se TODOS
// os cantos estão do lado de fora de um mesmo plano (ex: todos com x < -w,
// à esquerda da tela), a caixa inteira está fora e não precisa ser
// desenhada. (É um teste conservador: na dúvida, desenha.)
bool Cena_CaixaVisivel(const AABB& c)
{
    if (!g_TemMatrizVisao)
        return true;
    int fora[6] = { 0, 0, 0, 0, 0, 0 };
    for (int i = 0; i < 8; ++i)
    {
        glm::vec4 p = g_MatrizVisao * glm::vec4((i & 1) ? c.max.x : c.min.x,
                                                (i & 2) ? c.max.y : c.min.y,
                                                (i & 4) ? c.max.z : c.min.z, 1.0f);
        if (p.x < -p.w) ++fora[0];
        if (p.x >  p.w) ++fora[1];
        if (p.y < -p.w) ++fora[2];
        if (p.y >  p.w) ++fora[3];
        if (p.z < -p.w) ++fora[4];
        if (p.z >  p.w) ++fora[5];
    }
    for (int k = 0; k < 6; ++k)
        if (fora[k] == 8)
            return false;
    return true;
}

// true se uma parede no plano (eixo = coordenada) está "na frente" da casa,
// isto é, se a câmera e o centro da casa (origem) estão em lados opostos dela.
static bool ParedeNaFrente(int eixo, float coordenada)
{
    // O recorte é só para a câmera ver dentro da casa: para o sol, as
    // paredes continuam inteiras e fazem sombra dentro dos cômodos
    if (!g_ParedesRecortadas || g_PassoSombra)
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
        if (CaixaVisivel(p, caixa) && Cena_CaixaVisivel(caixa)) // recorte das paredes e frustum culling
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

// Caixa (no mundo) de uma árvore de folhagem plana, para o frustum culling
static AABB CaixaPlanta(const Planta& p)
{
    float r = 0.5f * p.altura;
    return { p.posicao - glm::vec3(r, 0.2f * p.altura, r), p.posicao + glm::vec3(r, 0.85f * p.altura, r) };
}

static void DesenharPlantas()
{
    for (const Planta& p : g_Plantas)
    {
        if (!Cena_CaixaVisivel(CaixaPlanta(p)))
            continue; // fora do campo de visão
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
// Móveis: modelos 3D (malhas poligonais) do Furniture Kit da Kenney,
// convertidos por tools/converter_modelos.py para data/models/. Cada arquivo
// foi separado em objetos por material ("sofa_carpet", "sofa_wood"...), e
// cada material recebe uma das texturas do jogo (veja MaterialDaParte).
//
// Coordenadas locais de cada móvel: base no chão (y = 0), centrado em
// x = z = 0 e com a "frente" virada para +z.

struct ParteModelo
{
    std::string objeto;   // nome em g_VirtualScene
    int         material; // material do jogo usado para desenhar a parte
};

struct ModeloDoMovel
{
    std::vector<ParteModelo> partes;
    glm::mat4                deslocamento; // posição do modelo dentro do móvel
    std::string              nome;
};

static std::vector<ModeloDoMovel> g_Modelos[NUM_TIPOS_MOVEL];
static AABB  g_CaixaLocal[NUM_TIPOS_MOVEL];
static float g_AlturaLampada = 1.65f; // centro da cúpula da luminária
static float g_AlturaColchao = 0.5f;  // topo do colchão da cama
static AABB  g_CaixaTela;            // tela do aparelho de TV (no sistema do móvel TELEVISAO)

bool Cena_EhEnfeite(TipoMovel tipo)
{
    return tipo == ESTATUA || tipo == VASO_PLANTA || tipo == LIXO;
}

// Material do jogo para cada material da Kenney
static int MaterialDaParte(const std::string& kenney)
{
    if (kenney == "wood" || kenney == "woodDark")     return MAT_MADEIRA;
    if (kenney == "carpet" || kenney == "carpetDarker" || kenney == "fur") return MAT_TECIDO;
    if (kenney == "carpetWhite")                      return MAT_TECIDO_CLARO;
    if (kenney == "_defaultMat")                      return MAT_CERAMICA;
    if (kenney == "lamp")                             return MAT_LAMPADA;
    if (kenney == "plant")                            return MAT_PLANTA;
    return MAT_METAL; // metal, metalDark, metalLight, glass
}

// Caixa (no sistema do móvel) de todas as partes de um modelo
static AABB CaixaDoModelo(const ModeloDoMovel& md)
{
    AABB res = { glm::vec3(1e30f), glm::vec3(-1e30f) };
    for (const ParteModelo& p : md.partes)
    {
        glm::vec3 bmin, bmax;
        GetVirtualObjectBBox(p.objeto.c_str(), bmin, bmax);
        for (int i = 0; i < 8; ++i)
        {
            glm::vec4 c((i & 1) ? bmax.x : bmin.x, (i & 2) ? bmax.y : bmin.y, (i & 4) ? bmax.z : bmin.z, 1.0f);
            glm::vec3 w = glm::vec3(md.deslocamento * c);
            res.min = glm::min(res.min, w);
            res.max = glm::max(res.max, w);
        }
    }
    return res;
}

static ModeloDoMovel Modelo(const std::string& nome, glm::mat4 deslocamento = Matrix_Identity())
{
    ModeloDoMovel md;
    md.nome = nome;
    md.deslocamento = deslocamento;
    for (const std::string& objeto : ObjetosComPrefixo(nome + "_"))
        md.partes.push_back({ objeto, MaterialDaParte(objeto.substr(nome.size() + 1)) });
    return md;
}

static void PrepararModelos()
{
    for (int t = 0; t < NUM_TIPOS_MOVEL; ++t)
        g_Modelos[t].clear();

    g_Modelos[MESA].push_back(Modelo("mesa"));
    g_Modelos[CADEIRA].push_back(Modelo("cadeira"));
    g_Modelos[SOFA].push_back(Modelo("sofa"));
    g_Modelos[CAMA].push_back(Modelo("cama"));
    g_Modelos[GELADEIRA].push_back(Modelo("geladeira"));
    g_Modelos[VASO_SANITARIO].push_back(Modelo("vaso"));
    g_Modelos[PIA].push_back(Modelo("pia"));
    g_Modelos[LUMINARIA].push_back(Modelo("luminaria"));
    g_Modelos[VASO_PLANTA].push_back(Modelo("planta"));

    // Balcão da cozinha: armário + pia de cozinha lado a lado
    g_Modelos[BALCAO].push_back(Modelo("armario",     Matrix_Translate(-0.43f, 0.0f, 0.0f)));
    g_Modelos[BALCAO].push_back(Modelo("cozinha_pia", Matrix_Translate( 0.43f, 0.0f, 0.0f)));

    // Televisão: rack + aparelho em cima dele
    ModeloDoMovel rack = Modelo("rack_tv");
    float altura_rack = CaixaDoModelo(rack).max.y;
    g_Modelos[TELEVISAO].push_back(rack);
    // O modelo da TV vem com a tela virada para -z (o suporte fica em +z);
    // giramos 180 graus para a tela ficar na frente do móvel (+z), como o rack
    ModeloDoMovel tv = Modelo("televisao", Matrix_Translate(0.0f, altura_rack, -0.05f) * Matrix_Rotate_Y(PI));
    g_Modelos[TELEVISAO].push_back(tv);

    // Caixa só da tela (a parte "televisao_metal" do modelo), onde fica a
    // placa com a imagem animada
    ModeloDoMovel so_tela = tv;
    so_tela.partes.clear();
    for (const ParteModelo& p : tv.partes)
        if (p.objeto == "televisao_metal")
            so_tela.partes.push_back(p);
    g_CaixaTela = so_tela.partes.empty() ? CaixaDoModelo(tv) : CaixaDoModelo(so_tela);

    // Caixa local de cada tipo = união das caixas dos seus modelos
    for (int t = 0; t < NUM_TIPOS_MOVEL; ++t)
    {
        if (g_Modelos[t].empty())
            continue;
        AABB total = { glm::vec3(1e30f), glm::vec3(-1e30f) };
        for (const ModeloDoMovel& md : g_Modelos[t])
        {
            AABB c = CaixaDoModelo(md);
            total.min = glm::min(total.min, c.min);
            total.max = glm::max(total.max, c.max);
        }
        g_CaixaLocal[t] = total;
    }
    g_CaixaLocal[ESTATUA] = { glm::vec3(-0.12f, 0.0f, -0.12f), glm::vec3(0.12f, 0.30f, 0.12f) };
    g_CaixaLocal[CARRO]   = { glm::vec3(-1.00f, 0.0f, -2.08f), glm::vec3(1.00f, 1.45f, 2.08f) };
    g_CaixaLocal[LIXEIRA] = { glm::vec3(-0.22f, 0.0f, -0.22f), glm::vec3(0.22f, 0.66f, 0.22f) };
    g_CaixaLocal[LIXO]    = { glm::vec3(-0.25f, 0.0f, -0.25f), glm::vec3(0.25f, 0.40f, 0.25f) };
    g_CaixaLocal[CHUVEIRO] = { glm::vec3(-0.45f, 0.0f, -0.45f), glm::vec3(0.45f, 2.15f, 0.45f) };

    // Medidas usadas pela luz e pela ação de dormir
    for (const ParteModelo& p : g_Modelos[LUMINARIA][0].partes)
        if (p.material == MAT_LAMPADA)
        {
            glm::vec3 bmin, bmax;
            GetVirtualObjectBBox(p.objeto.c_str(), bmin, bmax);
            g_AlturaLampada = 0.5f * (bmin.y + bmax.y);
        }
    for (const ParteModelo& p : g_Modelos[CAMA][0].partes)
        if (p.material == MAT_TECIDO)
        {
            glm::vec3 bmin, bmax;
            GetVirtualObjectBBox(p.objeto.c_str(), bmin, bmax);
            g_AlturaColchao = bmax.y;
        }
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

static void CorBase(glm::vec3 c); // definida mais abaixo

static void Esfera(const glm::mat4& M, int material, glm::vec3 c, glm::vec3 r)
{
    Cena_DesenharObjeto("the_sphere", M * Matrix_Translate(c.x, c.y, c.z) * Matrix_Scale(r.x, r.y, r.z), material);
}

// Saco de lixo preto (amarrado em cima), com a base em y = 0
static void DesenharSaco(const glm::mat4& M, float tamanho)
{
    float t = tamanho;
    CorBase(glm::vec3(0.10f, 0.10f, 0.11f));
    Esfera(M, MAT_PLASTICO, glm::vec3(0.0f, 0.28f * t, 0.0f), glm::vec3(0.27f * t, 0.3f * t, 0.25f * t));
    Esfera(M, MAT_PLASTICO, glm::vec3(0.0f, 0.6f * t, 0.0f), glm::vec3(0.06f * t, 0.08f * t, 0.06f * t)); // nó
}

// Lixeira da casa (com pedal). Com lixo dentro, o saco aparece dobrado na
// borda; cheia, a tampa fica levantada e o saco transborda.
static void DesenharLixeira(const glm::mat4& M, int lixo)
{
    CorBase(glm::vec3(0.72f, 0.74f, 0.76f));
    Cena_DesenharCaixa(M, MAT_ACO, glm::vec3(-0.2f, 0.0f, -0.2f), glm::vec3(0.2f, 0.6f, 0.2f));
    CorBase(glm::vec3(0.20f, 0.20f, 0.22f));
    Cena_DesenharCaixa(M, MAT_PLASTICO, glm::vec3(-0.08f, 0.0f, 0.2f), glm::vec3(0.08f, 0.04f, 0.27f)); // pedal
    if (lixo > 0)
    {
        CorBase(glm::vec3(0.10f, 0.10f, 0.11f));
        Cena_DesenharCaixa(M, MAT_PLASTICO, glm::vec3(-0.212f, 0.5f, -0.212f), glm::vec3(0.212f, 0.61f, 0.212f));
    }
    CorBase(glm::vec3(0.25f, 0.25f, 0.27f));
    if (lixo >= CAPACIDADE_LIXEIRA)
    {
        // Cheia: tampa aberta (girada para trás) e o saco saindo por cima
        glm::mat4 T = M * Matrix_Translate(0.0f, 0.62f, -0.2f) * Matrix_Rotate_X(-1.1f);
        Cena_DesenharCaixa(T, MAT_PLASTICO, glm::vec3(-0.21f, 0.0f, 0.0f), glm::vec3(0.21f, 0.04f, 0.42f));
        DesenharSaco(M * Matrix_Translate(0.0f, 0.42f, 0.0f), 0.8f);
        CorBase(glm::vec3(0.92f, 0.90f, 0.85f));
        Esfera(M, MAT_PINTURA, glm::vec3(0.12f, 0.7f, 0.1f), glm::vec3(0.06f)); // papel amassado
    }
    else
        Cena_DesenharCaixa(M, MAT_PLASTICO, glm::vec3(-0.21f, 0.6f, -0.21f), glm::vec3(0.21f, 0.65f, 0.21f));
}

// Lixo no chão. Um lixo só: caixa de pizza, lata com papel amassado ou
// pacote de salgadinho (escolhido pela posição); vários: saco de lixo.
static void DesenharLixo(const glm::mat4& M, int unidades, glm::vec3 posicao)
{
    Cena_DesenharSombra(posicao.x, posicao.z, 0.28f, 0.28f);
    if (unidades > 1)
    {
        DesenharSaco(M, 1.0f);
        return;
    }
    int variacao = Cena_VariacaoLixo(posicao);
    if (variacao == 0)
    {
        CorBase(glm::vec3(0.80f, 0.64f, 0.45f)); // caixa de pizza de papelão
        Cena_DesenharCaixa(M, MAT_PAPELAO, glm::vec3(-0.17f, 0.0f, -0.17f), glm::vec3(0.17f, 0.045f, 0.17f));
        CorBase(glm::vec3(0.75f, 0.15f, 0.10f));
        Cena_DesenharCaixa(M, MAT_PINTURA, glm::vec3(-0.08f, 0.045f, -0.08f), glm::vec3(0.08f, 0.048f, 0.08f));
    }
    else if (variacao == 1)
    {
        CorBase(glm::vec3(0.80f, 0.12f, 0.12f)); // lata deitada
        Cena_DesenharCaixa(M * Matrix_Rotate_Y(0.6f), MAT_ACO, glm::vec3(-0.035f, 0.0f, -0.065f), glm::vec3(0.035f, 0.07f, 0.065f));
        CorBase(glm::vec3(0.92f, 0.90f, 0.85f));
        Esfera(M, MAT_PINTURA, glm::vec3(0.13f, 0.05f, 0.05f), glm::vec3(0.06f, 0.05f, 0.055f)); // papel amassado
        Esfera(M, MAT_PINTURA, glm::vec3(-0.1f, 0.04f, 0.1f), glm::vec3(0.045f, 0.04f, 0.05f));
    }
    else
    {
        CorBase(glm::vec3(0.95f, 0.75f, 0.10f)); // pacote de salgadinho
        Esfera(M, MAT_PLASTICO, glm::vec3(0.0f, 0.03f, 0.0f), glm::vec3(0.13f, 0.03f, 0.18f));
        CorBase(glm::vec3(0.85f, 0.15f, 0.10f));
        Esfera(M, MAT_PLASTICO, glm::vec3(0.0f, 0.045f, 0.03f), glm::vec3(0.05f, 0.02f, 0.05f));
    }
}

// Box do chuveiro (coordenadas locais: base no chão, entrada virada para +z):
// piso de cerâmica com ralo, parede de azulejo no fundo, vidro de um lado,
// cortina do outro, cano e chuveiro de metal. A água são partículas (veja
// personagem.cpp, ação de tomar banho).
static void DesenharChuveiro(const glm::mat4& M)
{
    Cena_DesenharCaixa(M, MAT_CERAMICA,      glm::vec3(-0.45f, 0.0f, -0.45f), glm::vec3(0.45f, 0.07f, 0.45f)); // piso
    CorBase(glm::vec3(0.25f, 0.26f, 0.28f));
    Cena_DesenharCaixa(M, MAT_ACO,           glm::vec3(-0.05f, 0.07f, -0.05f), glm::vec3(0.05f, 0.075f, 0.05f)); // ralo
    Cena_DesenharCaixa(M, MAT_PISO_AZULEJO,  glm::vec3(-0.45f, 0.07f, -0.45f), glm::vec3(0.45f, 2.15f, -0.40f)); // fundo
    CorBase(glm::vec3(0.70f, 0.82f, 0.88f));
    Cena_DesenharCaixa(M, MAT_VIDRO,         glm::vec3( 0.42f, 0.07f, -0.40f), glm::vec3(0.45f, 1.95f, 0.45f));  // vidro
    Cena_DesenharCaixa(M, MAT_METAL,         glm::vec3(-0.45f, 1.98f, -0.40f), glm::vec3(-0.43f, 2.00f, 0.45f)); // varão
    CorBase(glm::vec3(0.35f, 0.55f, 0.75f));
    for (int i = 0; i < 4; ++i) // cortina com dobras (aberta, no lado -x)
    {
        float z0 = -0.40f + 0.12f * i;
        float x  = -0.44f + ((i & 1) ? 0.03f : 0.0f);
        Cena_DesenharCaixa(M, MAT_TECIDO_CLARO, glm::vec3(x - 0.01f, 0.25f, z0), glm::vec3(x + 0.01f, 1.97f, z0 + 0.12f));
    }
    Cena_DesenharCaixa(M, MAT_METAL, glm::vec3(-0.02f, 1.20f, -0.40f), glm::vec3(0.02f, 2.02f, -0.36f));  // cano
    Cena_DesenharCaixa(M, MAT_METAL, glm::vec3(-0.02f, 1.98f, -0.36f), glm::vec3(0.02f, 2.02f, -0.22f));  // braço
    Cena_DesenharCaixa(M, MAT_METAL, glm::vec3(-0.08f, 1.93f, -0.30f), glm::vec3(0.08f, 1.98f, -0.14f));  // chuveiro
    Cena_DesenharCaixa(M, MAT_METAL, glm::vec3(-0.05f, 1.05f, -0.40f), glm::vec3(0.05f, 1.15f, -0.36f));  // registro
}

static void DesenharMovel(const Movel& m, bool destacado)
{
    glm::mat4 M = MatrizDoMovel(m);

    if (m.tipo == ESTATUA)
    {
        DesenharEstatua(M);
        return;
    }
    if (m.tipo == CARRO)
    {
        // Modelo hierárquico do carro (veja corrida.cpp)
        Corrida_DesenharCarro(M, COR_CARRO_JOGADOR, 0.0f, 0.0f, false);
        return;
    }
    if (m.tipo == LIXEIRA)
    {
        DesenharLixeira(M, m.lixo);
        return;
    }
    if (m.tipo == LIXO)
    {
        DesenharLixo(M, m.lixo, m.posicao);
        return;
    }
    if (m.tipo == CHUVEIRO)
    {
        DesenharChuveiro(M);
        return;
    }

    // Se o móvel está destacado (modo decoração), o uniform "highlight" já
    // tem o verde/vermelho; nesse caso a cúpula apagada não o sobrescreve.
    for (const ModeloDoMovel& md : g_Modelos[m.tipo])
        for (const ParteModelo& p : md.partes)
        {
            bool cupula_apagada = (p.material == MAT_LAMPADA && m.desligado && !destacado);
            if (cupula_apagada)
                glUniform4f(g_highlight_uniform, 0.25f, 0.22f, 0.18f, 0.7f);
            Cena_DesenharObjeto(p.objeto.c_str(), M * md.deslocamento, p.material);
            if (cupula_apagada)
                glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
        }

    // Tela da TV: placa fina na frente do aparelho (Blinn-Phong; quando
    // ligada mostra uma imagem animada, veja MAT_TELA no shader)
    if (m.tipo == TELEVISAO)
    {
        glUniform1i(g_tv_on_uniform, m.tv_ligada ? 1 : 0);
        // A tela do modelo fica 1 cm atrás da moldura: a placa vai da tela
        // até um pouco à frente da moldura, cobrindo só a área da tela
        const AABB& c = g_CaixaTela;
        Caixa(M, MAT_TELA, glm::vec3(c.min.x, c.min.y, c.max.z),
                           glm::vec3(c.max.x, c.max.y, c.max.z + 0.012f));
    }
}

// ---------------------------------------------------------------------------
// Física das portas: a folha gira em torno da dobradiça e para ao encostar
// em um móvel.

static glm::vec3 DirecaoFolha(const Porta& p, float angulo)
{
    float a = p.rotacao_base + p.sentido * angulo; // mesma rotação do desenho
    return glm::vec3(std::cos(a), 0.0f, -std::sin(a));
}

// true se a folha da porta, aberta no ângulo dado, encosta na caixa "c".
// Teste no plano XZ: pontos ao longo da folha (e dos dois lados dela, pela
// espessura) contra a caixa do móvel.
static bool FolhaColideCaixa(const Porta& p, float angulo, const AABB& c)
{
    glm::vec3 dir = DirecaoFolha(p, angulo);
    glm::vec3 normal(-dir.z, 0.0f, dir.x);
    for (float t = 0.05f; t <= LARGURA_PORTA + 1e-3f; t += 0.05f)
        for (int lado = -1; lado <= 1; ++lado)
        {
            glm::vec3 q = p.dobradica + dir * t + normal * (0.03f * lado);
            if (Intersecao_PontoXZ_AABB(q.x, q.z, c))
                return true;
        }
    return false;
}

// Maior ângulo (de 0 até ANGULO_ABERTA) que a folha alcança sem encostar em
// nenhum móvel (ou só no móvel "so_este", se >= 0)
static float AnguloMaximo(const Porta& p, int so_este)
{
    // Só interessam os móveis ao alcance da folha
    std::vector<AABB> perto;
    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        const Movel& m = g_Moveis[i];
        if ((so_este >= 0 && (int)i != so_este) || Cena_EhEnfeite(m.tipo) || m.tipo == CARRO)
            continue;
        AABB c = Cena_AABBDoMovel(m);
        glm::vec3 q = glm::clamp(p.dobradica, c.min, c.max);
        if (glm::length(glm::vec2(q.x - p.dobradica.x, q.z - p.dobradica.z)) < LARGURA_PORTA + 0.05f)
            perto.push_back(c);
    }
    if (perto.empty())
        return ANGULO_ABERTA;

    const float passo = PI_PORTA / 180.0f; // 1 grau
    for (float a = 0.0f; a <= ANGULO_ABERTA; a += passo)
        for (const AABB& c : perto)
            if (FolhaColideCaixa(p, a, c))
                return std::max(0.0f, a - passo);
    return ANGULO_ABERTA;
}

void Cena_AtualizarPortas()
{
    for (Porta& p : g_Portas)
    {
        p.angulo_max = AnguloMaximo(p, -1);
        p.angulo = std::min(p.angulo, p.angulo_max);
    }
}

int   Cena_NumPortas()                 { return (int)g_Portas.size(); }
float Cena_AnguloPorta(int i)          { return g_Portas[i].angulo; }
float Cena_AnguloMaximoPorta(int i)    { return g_Portas[i].angulo_max; }
bool  Cena_PortaTravada(int i)         { return g_Portas[i].angulo_max < ANGULO_PASSAGEM; }

// Vão da porta (fechada), com a espessura da parede. Quando a porta está
// travada, essa caixa é um obstáculo como as paredes.
static AABB VaoDaPorta(const Porta& p, float profundidade)
{
    glm::vec3 centro = p.dobradica + DirecaoFolha(p, 0.0f) * (LARGURA_PORTA / 2.0f);
    glm::vec3 meio(LARGURA_PORTA / 2.0f, 0.0f, LARGURA_PORTA / 2.0f);
    meio[p.eixo_parede] = profundidade;
    return { centro - meio, centro + meio + glm::vec3(0.0f, ALTURA_PORTA, 0.0f) };
}

bool Cena_MovelBloqueiaPorta(int indice)
{
    const Movel& m = g_Moveis[indice];
    if (Cena_EhEnfeite(m.tipo) || m.tipo == CARRO)
        return false;
    AABB a = Cena_AABBDoMovel(m);
    for (const Porta& p : g_Portas)
    {
        // Na passagem (dos dois lados do vão) ou no caminho da folha
        if (Intersecao_AABB_AABB(a, VaoDaPorta(p, 0.6f)))
            return true;
        if (AnguloMaximo(p, indice) < ANGULO_PASSAGEM)
            return true;
    }
    return false;
}

void Cena_AjustarEnfeites()
{
    for (size_t i = 0; i < g_Moveis.size(); ++i)
        if (Cena_EhEnfeite(g_Moveis[i].tipo) && g_Moveis[i].tipo != LIXO) // o lixo fica no chão
            g_Moveis[i].posicao.y = Cena_AlturaApoio(g_Moveis[i].posicao.x, g_Moveis[i].posicao.z, (int)i);
}

int Cena_Comodo(glm::vec3 p)
{
    if (p.x < -6.0f || p.x > 6.0f || p.z < -4.0f || p.z > 4.0f)
        return 0; // fora (inclui a face externa das paredes)
    if (p.x < 1.0f)
        return 1; // sala + cozinha
    return (p.z < 1.0f) ? 2 : 3; // quarto ou banheiro
}

// ---------------------------------------------------------------------------
// Vizinhança: casas vizinhas, árvores 3D, cercas vivas, cercas, pedras e
// objetos de rua (veja cenario.h). Cada objeto tem uma caixa de colisão,
// para o personagem não atravessá-lo.

enum TipoAdereco
{
    AD_CASA, AD_ARVORE, AD_PINHEIRO, AD_ARBUSTO, AD_SEBE, AD_CERCA, AD_PEDRA,
    AD_CORREIO, AD_BANCO, AD_HIDRANTE, AD_LIXEIRA, AD_CANTEIRO
};

struct Adereco
{
    TipoAdereco tipo;
    glm::vec3   posicao;
    float       rotacao;  // em torno de y
    float       a, b;     // tamanhos (altura da árvore, comprimento da cerca...)
    float       semente;  // variação de forma e cor
    glm::vec3   cor;      // caixa de correio
    EstiloCasa  estilo;   // casas
    AABB        caixa;    // colisão (no mundo)
    AABB        desenho;  // tudo o que é desenhado (copa, chaminé, sombra...), para o frustum culling
};
static std::vector<Adereco> g_Aderecos;
static glm::vec3 g_LixeiraRua(-4.1f, 0.0f, 9.5f); // lixeira da rua (onde o lixo é jogado fora)
static int       g_SacosRua = 0;                  // sacos jogados fora (até 3 aparecem ao lado dela)

// Caixa (no mundo) de uma caixa local [lmin, lmax] girada em torno de y e
// transladada para "pos"
static AABB CaixaGirada(glm::vec3 pos, float rot, glm::vec3 lmin, glm::vec3 lmax)
{
    glm::mat4 M = Matrix_Translate(pos.x, pos.y, pos.z) * Matrix_Rotate_Y(rot);
    AABB r = { glm::vec3(1e30f), glm::vec3(-1e30f) };
    for (int i = 0; i < 4; ++i)
    {
        glm::vec4 c((i & 1) ? lmax.x : lmin.x, 0.0f, (i & 2) ? lmax.z : lmin.z, 1.0f);
        glm::vec3 w = glm::vec3(M * c);
        r.min = glm::min(r.min, w);
        r.max = glm::max(r.max, w);
    }
    r.min.y = pos.y + lmin.y;
    r.max.y = pos.y + lmax.y;
    return r;
}

static void Adicionar(TipoAdereco tipo, float x, float z, float rot, float a = 1.0f, float b = 1.0f,
                      float semente = 0.0f, glm::vec3 cor = glm::vec3(1.0f))
{
    Adereco ad;
    ad.tipo = tipo; ad.posicao = glm::vec3(x, 0.0f, z); ad.rotacao = rot;
    ad.a = a; ad.b = b; ad.semente = semente; ad.cor = cor;
    ad.estilo = EstiloCasa();
    glm::vec3 lmin(-0.3f, 0.0f, -0.3f), lmax(0.3f, 1.0f, 0.3f);
    switch (tipo)
    {
        case AD_ARVORE:   lmin = glm::vec3(-0.25f, 0.0f, -0.25f); lmax = glm::vec3(0.25f, a, 0.25f); break; // tronco
        case AD_PINHEIRO: lmin = glm::vec3(-0.25f, 0.0f, -0.25f); lmax = glm::vec3(0.25f, a, 0.25f); break;
        case AD_ARBUSTO:  lmin = glm::vec3(-0.6f * a, 0.0f, -0.6f * a); lmax = glm::vec3(0.6f * a, a, 0.6f * a); break;
        case AD_SEBE:     lmin = glm::vec3(0.0f, 0.0f, -0.45f); lmax = glm::vec3(a, b, 0.45f); break;
        case AD_CERCA:    lmin = glm::vec3(0.0f, 0.0f, -0.1f);  lmax = glm::vec3(a, 1.15f, 0.15f); break;
        case AD_PEDRA:    lmin = glm::vec3(-a, 0.0f, -a);       lmax = glm::vec3(1.2f * a, 0.6f * a, a); break;
        case AD_CORREIO:  lmin = glm::vec3(-0.15f, 0.0f, -0.28f); lmax = glm::vec3(0.15f, 1.4f, 0.28f); break;
        case AD_BANCO:    lmin = glm::vec3(-0.9f, 0.0f, -0.3f);  lmax = glm::vec3(0.9f, 1.0f, 0.25f); break;
        case AD_HIDRANTE: lmin = glm::vec3(-0.22f, 0.0f, -0.2f); lmax = glm::vec3(0.22f, 0.75f, 0.2f); break;
        case AD_LIXEIRA:  lmin = glm::vec3(-0.31f, 0.0f, -0.31f); lmax = glm::vec3(0.31f, 1.0f, 0.31f); break;
        case AD_CANTEIRO: lmin = glm::vec3(-a / 2, 0.0f, -b / 2); lmax = glm::vec3(a / 2, 0.35f, b / 2); break;
        default: break;
    }
    ad.caixa = CaixaGirada(ad.posicao, rot, lmin, lmax);

    // Caixa de desenho: maior que a de colisão onde o desenho passa dela
    // (a colisão da árvore é só o tronco; a copa, os arbustos, o topo da
    // cerca viva e as sombras de contato vão além)
    glm::vec3 dmin = lmin, dmax = lmax;
    switch (tipo)
    {
        case AD_ARVORE:   dmin = glm::vec3(-0.4f * a, 0.0f, -0.4f * a); dmax = glm::vec3(0.4f * a, a, 0.4f * a); break;
        case AD_PINHEIRO: dmin = glm::vec3(-0.3f * a, 0.0f, -0.3f * a); dmax = glm::vec3(0.3f * a, a, 0.3f * a); break;
        case AD_ARBUSTO:  dmin = glm::vec3(-0.9f * a, 0.0f, -0.9f * a); dmax = glm::vec3(0.9f * a, a, 0.9f * a); break;
        case AD_SEBE:     dmin.x -= 0.2f; dmax.x += 0.2f; dmax.y = b + 0.25f; break;
        case AD_PEDRA:    dmin = glm::vec3(-1.3f * a, 0.0f, -1.3f * a); dmax = glm::vec3(1.3f * a, 0.6f * a, 1.3f * a); break;
        case AD_BANCO:    dmin = glm::vec3(-0.95f, 0.0f, -0.4f); dmax = glm::vec3(0.95f, 1.0f, 0.4f); break;
        default: break;
    }
    ad.desenho = CaixaGirada(ad.posicao, rot, dmin, dmax);
    g_Aderecos.push_back(ad);
}

static void AdicionarCasa(float x, float z, float rot, const EstiloCasa& e)
{
    Adereco ad;
    ad.tipo = AD_CASA; ad.posicao = glm::vec3(x, 0.0f, z); ad.rotacao = rot;
    ad.a = ad.b = ad.semente = 0.0f; ad.cor = glm::vec3(1.0f);
    ad.estilo = e;
    glm::vec3 t = Cenario_TamanhoCasa(e);
    ad.caixa = CaixaGirada(ad.posicao, rot, glm::vec3(-t.x, 0.0f, -t.z), glm::vec3(t.x, t.y, t.z));
    // Desenho: + chaminé (acima da cumeeira) e entrada da garagem (na frente)
    ad.desenho = CaixaGirada(ad.posicao, rot, glm::vec3(-t.x, 0.0f, -t.z), glm::vec3(t.x, t.y + 1.0f, t.z + 3.2f));
    g_Aderecos.push_back(ad);
}

static EstiloCasa Estilo(float largura, float profundidade, int andares, ParedeCasa parede,
                         glm::vec3 cor_parede, glm::vec3 cor_telhado, glm::vec3 cor_porta,
                         bool garagem, bool chamine)
{
    EstiloCasa e;
    e.largura = largura; e.profundidade = profundidade; e.andares = andares; e.parede = parede;
    e.cor_parede = cor_parede; e.cor_telhado = cor_telhado; e.cor_porta = cor_porta;
    e.garagem = garagem; e.chamine = chamine;
    return e;
}

// Caminho de pedra (peça fixa do chão, sem colisão) de (x, z0) até (x, z1)
static void Caminho(float x, float z0, float z1)
{
    Caixa(MAT_PEDRA, glm::vec3(x - 0.7f, -0.06f, std::min(z0, z1)), glm::vec3(x + 0.7f, -0.004f, std::max(z0, z1)));
}

static void ConstruirVizinhanca()
{
    g_Aderecos.clear();

    const glm::vec3 vermelho_telha(0.62f, 0.26f, 0.18f), cinza_telha(0.32f, 0.32f, 0.35f),
                    marrom_telha(0.45f, 0.30f, 0.22f), azul_telha(0.26f, 0.33f, 0.46f);

    // Calçada do outro lado da rua
    Caixa(MAT_PEDRA, glm::vec3(-120.0f, -0.06f, 17.6f), glm::vec3(120.0f, -0.005f, 19.2f));

    // Casas do outro lado da rua, de frente para ela (-z). A porta fica em
    // x_porta no sistema da casa; girada 180 graus, vai para x - x_porta.
    struct { float x; EstiloCasa e; glm::vec3 cor_correio; } frente[] = {
        { -21.0f, Estilo(9.0f, 7.0f, 1, PAREDE_REBOCO, glm::vec3(0.93f, 0.85f, 0.60f), vermelho_telha,
                         glm::vec3(0.20f, 0.45f, 0.30f), true,  false), glm::vec3(0.20f, 0.30f, 0.65f) },
        {  -8.0f, Estilo(8.0f, 8.0f, 2, PAREDE_TIJOLO, glm::vec3(1.0f),               cinza_telha,
                         glm::vec3(0.92f, 0.92f, 0.90f), false, true),  glm::vec3(0.15f, 0.15f, 0.17f) },
        {   5.5f, Estilo(10.0f, 7.0f, 1, PAREDE_TABUAS, glm::vec3(0.55f, 0.68f, 0.80f), marrom_telha,
                         glm::vec3(0.75f, 0.15f, 0.12f), true,  false), glm::vec3(0.75f, 0.15f, 0.12f) },
        {  19.5f, Estilo(8.0f, 7.5f, 2, PAREDE_REBOCO, glm::vec3(0.93f, 0.74f, 0.70f), vermelho_telha,
                         glm::vec3(0.18f, 0.25f, 0.45f), false, true),  glm::vec3(0.85f, 0.85f, 0.85f) },
    };
    for (int i = 0; i < 4; ++i)
    {
        const EstiloCasa& e = frente[i].e;
        float zc = 19.2f + 4.0f + e.profundidade / 2.0f;
        AdicionarCasa(frente[i].x, zc, PI, e);
        float x_porta = frente[i].x - (e.garagem ? -e.largura / 4.0f : 0.0f);
        Caminho(x_porta, 19.2f, zc - e.profundidade / 2.0f);
        Adicionar(AD_CORREIO, x_porta + 1.3f, 19.8f, PI, 1.0f, 1.0f, 0.0f, frente[i].cor_correio);
        // Árvore no jardim da frente e pinheiros atrás
        float lado = (i % 2) ? 1.0f : -1.0f;
        Adicionar(AD_ARVORE, frente[i].x + lado * (e.largura / 2.0f - 0.5f), 21.0f, 0.0f, 5.5f + 1.0f * i, 1.0f, 0.13f * i + 0.1f);
        Adicionar(AD_PINHEIRO, frente[i].x - lado * 2.5f, zc + e.profundidade / 2.0f + 3.5f, 0.0f, 8.0f + i, 1.0f, 0.21f * i);
        Adicionar(AD_CANTEIRO, x_porta - 1.9f * lado, 20.6f, 0.0f, 2.0f, 0.8f, 0.3f * i + 0.05f);
    }
    // Cercas brancas entre os lotes do outro lado da rua (ao longo de +z)
    for (float x : { -14.5f, -1.2f, 12.5f })
        Adicionar(AD_CERCA, x, 20.0f, -PI / 2.0f, 12.0f);

    // Vizinhos dos dois lados da casa, de frente para a rua (+z)
    EstiloCasa esquerda = Estilo(9.0f, 8.0f, 1, PAREDE_REBOCO, glm::vec3(0.72f, 0.83f, 0.66f), cinza_telha,
                                 glm::vec3(0.55f, 0.32f, 0.18f), true, false);
    EstiloCasa direita  = Estilo(8.0f, 8.0f, 2, PAREDE_TABUAS, glm::vec3(0.92f, 0.92f, 0.88f), azul_telha,
                                 glm::vec3(0.70f, 0.12f, 0.12f), false, true);
    AdicionarCasa(-22.0f, -0.5f, 0.0f, esquerda);
    AdicionarCasa( 22.0f, -0.5f, 0.0f, direita);
    Caminho(-22.0f - esquerda.largura / 4.0f, 3.5f, 10.0f);
    Caminho( 22.0f, 3.5f, 10.0f);
    Adicionar(AD_CORREIO, -22.0f - esquerda.largura / 4.0f + 1.3f, 9.4f, 0.0f, 1.0f, 1.0f, 0.0f, glm::vec3(0.85f, 0.70f, 0.15f));
    Adicionar(AD_CORREIO,  23.3f, 9.4f, 0.0f, 1.0f, 1.0f, 0.0f, glm::vec3(0.25f, 0.45f, 0.30f));
    // Cercas vivas separando os terrenos (ao longo de +z)
    Adicionar(AD_SEBE, -13.5f, -9.0f, -PI / 2.0f, 18.0f, 1.3f);
    Adicionar(AD_SEBE,  13.5f, -9.0f, -PI / 2.0f, 18.0f, 1.3f);

    // Casas atrás (de frente para a outra rua, -z: vemos os fundos delas)
    AdicionarCasa(-7.0f, -26.0f, PI, Estilo(9.0f, 7.0f, 1, PAREDE_REBOCO, glm::vec3(0.90f, 0.88f, 0.80f), marrom_telha,
                                            glm::vec3(0.3f, 0.3f, 0.3f), false, true));
    AdicionarCasa(12.0f, -25.0f, PI, Estilo(8.5f, 8.0f, 2, PAREDE_TIJOLO, glm::vec3(1.0f), vermelho_telha,
                                            glm::vec3(0.3f, 0.3f, 0.3f), true, false));

    // Árvores 3D em volta do terreno (além das árvores de folhagem plana)
    struct { TipoAdereco t; float x, z, h; } arvores[] = {
        { AD_ARVORE,  -11.5f,  3.0f, 6.5f }, { AD_PINHEIRO,  11.5f, -2.5f, 7.5f },
        { AD_ARVORE,   -3.5f, -11.0f, 7.0f }, { AD_PINHEIRO,   8.5f, -12.5f, 8.5f },
        { AD_PINHEIRO, -17.0f, -14.0f, 9.0f }, { AD_ARVORE,   18.0f, -13.0f, 7.5f },
        { AD_ARVORE,  -27.0f,  8.0f, 6.0f }, { AD_PINHEIRO,  27.5f,  7.0f, 8.0f },
        { AD_ARVORE,    0.5f, -17.0f, 6.5f }, { AD_PINHEIRO, -24.0f, -9.0f, 8.0f },
    };
    for (int i = 0; i < 10; ++i)
        Adicionar(arvores[i].t, arvores[i].x, arvores[i].z, 0.0f, arvores[i].h, 1.0f, 0.37f * i + 0.11f);
    for (int i = 0; i < 6; ++i) // arbustos soltos
        Adicionar(AD_ARBUSTO, -12.0f + 4.8f * i + (i % 2) * 1.2f, -6.5f - 1.5f * (i % 3), 0.0f, 1.0f + 0.15f * (i % 3), 1.0f, 0.19f * i);

    // Na frente da casa do personagem: caixa de correio, lixeira, banco,
    // canteiros dos dois lados do caminho, pedras e hidrantes na calçada
    Adicionar(AD_CORREIO, -1.1f, 9.4f, 0.0f, 1.0f, 1.0f, 0.0f, glm::vec3(0.20f, 0.35f, 0.70f));
    Adicionar(AD_LIXEIRA, -4.1f, 9.5f, 0.0f);
    g_LixeiraRua = glm::vec3(-4.1f, 0.0f, 9.5f);
    g_SacosRua = 0;
    Adicionar(AD_BANCO,    3.6f, 8.0f, 0.0f);
    Adicionar(AD_CANTEIRO, -4.7f, 7.4f, 0.0f, 1.8f, 0.8f, 0.71f);
    Adicionar(AD_CANTEIRO, -0.3f, 7.4f, 0.0f, 1.8f, 0.8f, 0.43f);
    Adicionar(AD_PEDRA,     5.7f, 8.4f, 0.0f, 0.45f, 1.0f, 0.3f);
    Adicionar(AD_PEDRA,    -5.8f, 8.7f, 0.0f, 0.35f, 1.0f, 0.8f);
    Adicionar(AD_PEDRA,     1.5f, 8.9f, 0.0f, 0.28f, 1.0f, 0.55f);
    Adicionar(AD_HIDRANTE,  6.8f, 10.9f, 0.0f);
    Adicionar(AD_HIDRANTE, -15.0f, 10.9f, 0.0f);
    Adicionar(AD_HIDRANTE, 13.0f, 18.4f, 0.0f);

    // Anel de árvores (folhagem plana, baratas de desenhar) entre 34 e 68 m:
    // preenche o horizonte, onde a névoa vai escondendo tudo. Fora da rua e
    // longe das casas.
    for (int i = 0; i < 70; ++i)
    {
        float hx = std::sin(i * 12.9898f) * 43758.5453f; hx -= std::floor(hx);
        float hz = std::sin(i * 78.233f) * 43758.5453f;  hz -= std::floor(hz);
        float hh = std::sin(i * 37.719f) * 43758.5453f;  hh -= std::floor(hh);
        float ang = 2.0f * PI * (i + 0.6f * hx) / 70.0f;
        float raio = 34.0f + 34.0f * hz;
        glm::vec3 pos(raio * std::cos(ang), 0.0f, raio * std::sin(ang));
        if (pos.z > 8.5f && pos.z < 21.0f)
            continue; // rua e calçadas
        bool livre = true;
        for (const Adereco& ad : g_Aderecos)
            if (ad.tipo == AD_CASA && pos.x > ad.caixa.min.x - 3.0f && pos.x < ad.caixa.max.x + 3.0f &&
                                      pos.z > ad.caixa.min.z - 3.0f && pos.z < ad.caixa.max.z + 3.0f)
                livre = false;
        if (livre)
            g_Plantas.push_back({ pos, 6.0f + 4.0f * hh, 0.4f });
    }
}

static void DesenharVizinhanca()
{
    for (const Adereco& ad : g_Aderecos)
    {
        glm::mat4 M = Matrix_Translate(ad.posicao.x, ad.posicao.y, ad.posicao.z) * Matrix_Rotate_Y(ad.rotacao);
        // Nível de detalhe: longe da câmera (pequeno na tela e já com névoa),
        // janelas sem moldura e cercas sem ripas, para desenhar menos peças
        // Fora do campo de visão: não desenha (frustum culling), testando a
        // caixa de tudo o que o objeto desenha
        if (!Cena_CaixaVisivel(ad.desenho))
            continue;
        // Entre a câmera e o ponto que ela olha: não desenha (não tapa a
        // vista). Objetos baixos (canteiros, pedras, caixas de correio...)
        // não tapam nada e continuam aparecendo.
        bool alto = (ad.desenho.max.y - ad.desenho.min.y) > 1.2f;
        if (alto && TapaAVista(ad.desenho))
            continue;

        glm::vec3 centro = (ad.caixa.min + ad.caixa.max) * 0.5f;
        bool perto = glm::length(centro - g_PosicaoCamera) < 28.0f;
        switch (ad.tipo)
        {
            case AD_CASA:     Cenario_Casa(M, ad.estilo, perto); break;
            case AD_ARVORE:   Cenario_Arvore(M, ad.a, 0, ad.semente); break;
            case AD_PINHEIRO: Cenario_Arvore(M, ad.a, 1, ad.semente); break;
            case AD_ARBUSTO:  Cenario_Arbusto(M, ad.a, ad.semente); break;
            case AD_SEBE:     Cenario_Sebe(M, ad.a, ad.b); break;
            case AD_CERCA:    Cenario_Cerca(M, ad.a, perto); break;
            case AD_PEDRA:    Cenario_Pedra(M, ad.a, ad.semente); break;
            case AD_CORREIO:  Cenario_CaixaCorreio(M, ad.cor); break;
            case AD_BANCO:    Cenario_Banco(M); break;
            case AD_HIDRANTE: Cenario_Hidrante(M); break;
            case AD_LIXEIRA:  Cenario_Lixeira(M); break;
            case AD_CANTEIRO: Cenario_Canteiro(M, ad.a, ad.b, ad.semente); break;
        }
    }

    // Sacos de lixo que o personagem jogou fora, ao lado da lixeira da rua
    for (int i = 0; i < std::min(g_SacosRua, 3); ++i)
    {
        glm::vec3 p = g_LixeiraRua + glm::vec3(0.55f + 0.42f * i, 0.0f, 0.05f * (i % 2));
        DesenharSaco(Matrix_Translate(p.x, 0.0f, p.z) * Matrix_Rotate_Y(0.7f * i), 0.9f);
    }
}

// ---------------------------------------------------------------------------
// Lixo

int Cena_CriarLixo(glm::vec3 perto, int unidades)
{
    static int contador = 0;
    ++contador;
    perto.y = 0.0f;
    bool dentro = Cena_Comodo(perto) != 0;
    for (float r = 0.0f; r <= 2.5f; r += 0.25f)
    {
        int n = (r == 0.0f) ? 1 : 12;
        for (int k = 0; k < n; ++k)
        {
            float a = 2.0f * PI * (k + 0.37f * contador) / n;
            glm::vec3 p = perto + glm::vec3(r * std::cos(a), 0.0f, r * std::sin(a));
            // No mesmo cômodo (ou fora da casa, se começou fora), fora da
            // rua, longe de paredes e móveis e de outro lixo
            if (Cena_Comodo(p) != Cena_Comodo(perto)) continue;
            if (!dentro && p.z > 11.4f && p.z < 17.8f) continue;
            if (Cena_EsferaColide(glm::vec3(p.x, 0.3f, p.z), 0.28f, -1)) continue;
            bool perto_de_lixo = false;
            for (const Movel& m : g_Moveis)
                if (m.tipo == LIXO && glm::length(m.posicao - p) < 0.5f) perto_de_lixo = true;
            if (perto_de_lixo) continue;

            Movel m = { LIXO, p, 1.3f * contador };
            m.lixo = std::max(1, unidades);
            g_Moveis.push_back(m);
            return (int)g_Moveis.size() - 1;
        }
    }
    return -1; // sem lugar livre
}

int Cena_VariacaoLixo(glm::vec3 posicao)
{
    float h = std::sin(posicao.x * 12.9898f + posicao.z * 78.233f) * 43758.5453f;
    return (int)((h - std::floor(h)) * 3.0f) % 3;
}

int Cena_LixoNoChao()
{
    int n = 0;
    for (const Movel& m : g_Moveis)
        if (m.tipo == LIXO)
            n += std::max(1, m.lixo);
    return n;
}

void Cena_PontoLixeiraRua(glm::vec3& ponto, float& rotacao)
{
    ponto = g_LixeiraRua + glm::vec3(0.0f, 0.0f, 0.75f); // na calçada, na frente dela
    rotacao = PI;                                        // olhando para ela (-z)
}

void Cena_SacoNaLixeiraRua()
{
    ++g_SacosRua;
}

// ---------------------------------------------------------------------------

void Cena_Inicializar()
{
    ConstruirCasa();
    ConstruirJardim();
    ConstruirVizinhanca();
    ++g_VersaoCenario; // obstáculos fixos novos (cache do cálculo de caminho)
    PrepararModelos();
    g_TempoCena = 0.0f;

    g_Moveis.clear();

    // Sala de jantar: mesa com três cadeiras (instâncias do mesmo modelo)
    g_Moveis.push_back({MESA,    glm::vec3(-3.5f,  0.0f, 2.0f),  0.0f});
    g_Moveis.push_back({CADEIRA, glm::vec3(-3.5f,  0.0f, 1.3f),  0.0f});
    g_Moveis.push_back({CADEIRA, glm::vec3(-3.5f,  0.0f, 2.7f),  PI});
    g_Moveis.push_back({CADEIRA, glm::vec3(-4.6f,  0.0f, 2.0f),  PI / 2.0f});

    // Em cima da mesa: estátua (coelho) e vaso de planta
    float tampo = g_CaixaLocal[MESA].max.y;
    g_Moveis.push_back({ESTATUA,     glm::vec3(-3.85f, tampo, 2.0f), 0.4f});
    g_Moveis.push_back({VASO_PLANTA, glm::vec3(-3.10f, tampo, 2.0f), 0.0f});

    // Sala de estar: sofá de frente para a TV
    g_Moveis.push_back({SOFA,      glm::vec3(-3.0f, 0.0f, -3.5f), 0.0f});
    g_Moveis.push_back({TELEVISAO, glm::vec3(-3.0f, 0.0f, -1.3f), PI});
    g_Moveis.push_back({LUMINARIA, glm::vec3(-5.5f, 0.0f, -3.6f), 0.0f});

    // Cozinha
    g_Moveis.push_back({BALCAO,    glm::vec3(-0.95f, 0.0f, -3.5f),  0.0f});
    g_Moveis.push_back({GELADEIRA, glm::vec3( 0.42f, 0.0f, -3.65f), 0.0f});

    // Quarto
    g_Moveis.push_back({CAMA, glm::vec3(4.5f, 0.0f, -2.82f), 0.0f});

    // Banheiro
    g_Moveis.push_back({VASO_SANITARIO, glm::vec3(5.45f, 0.0f, 3.0f),  -PI / 2.0f});
    g_Moveis.push_back({PIA,            glm::vec3(3.0f,  0.0f, 3.65f), PI});

    // Box do chuveiro no canto do banheiro (entrada virada para o vaso)
    g_Moveis.push_back({CHUVEIRO, glm::vec3(5.43f, 0.0f, 1.56f), 0.0f});

    // Lixeira da casa, no canto da sala de jantar (de frente para a sala)
    g_Moveis.push_back({LIXEIRA, glm::vec3(-5.55f, 0.0f, 3.55f), PI / 2.0f});

    // Carro estacionado na rua, na faixa perto da calçada, de frente para +x.
    // A porta do motorista (lado +x do modelo) fica virada para a casa.
    g_Moveis.push_back({CARRO, glm::vec3(-6.5f, 0.0f, 13.1f), PI / 2.0f});

    Cena_AtualizarPortas();

    // Aviso (no terminal) se algum móvel começar em posição inválida (o
    // carro fica fora da casa de propósito)
    for (size_t i = 0; i < g_Moveis.size(); ++i)
        if (g_Moveis[i].tipo != CARRO && !Cena_PosicaoValida((int)i))
        {
            AABB c = Cena_AABBDoMovel(g_Moveis[i]);
            fprintf(stderr, "AVISO: movel %d (tipo %d) comeca em posicao invalida: x [%.2f, %.2f] y [%.2f, %.2f] z [%.2f, %.2f]\n",
                    (int)i, (int)g_Moveis[i].tipo, c.min.x, c.max.x, c.min.y, c.max.y, c.min.z, c.max.z);
        }
}

void Cena_Atualizar(float dt, glm::vec3 posicao_personagem)
{
    g_TempoCena += dt;
    Cena_AtualizarPortas();

    for (Porta& p : g_Portas)
    {
        // Centro do vão da porta (fechada)
        glm::vec3 dir(std::cos(p.rotacao_base), 0.0f, -std::sin(p.rotacao_base));
        glm::vec3 centro = p.dobradica + dir * (LARGURA_PORTA / 2.0f);
        glm::vec3 d = posicao_personagem - centro;
        d.y = 0.0f;

        // Abre se o personagem está perto; a velocidade depende de dt. A
        // folha não passa do ponto em que encosta em um móvel.
        float alvo = (glm::length(d) < 1.4f) ? p.angulo_max : 0.0f;
        p.angulo += (alvo - p.angulo) * std::min(1.0f, 4.0f * dt);
        p.angulo = std::min(p.angulo, p.angulo_max);
    }
}

static float ElevacaoSol(); // definida abaixo (ciclo do dia)

// Quanto o poste está aceso (0 a 1): acende ao anoitecer, cada um um pouco
// depois do outro, e o brilho cresce em ~10 minutos do jogo
static float BrilhoPoste(const Poste& p)
{
    float limite = 0.04f + p.atraso;
    float t = (limite - ElevacaoSol()) / 0.03f;
    t = std::max(0.0f, std::min(1.0f, t));
    return t * t * (3.0f - 2.0f * t);
}

// Posição da lâmpada (no mundo), na ponta do braço do poste
static glm::vec3 LampadaPoste(const Poste& p)
{
    return p.base + glm::vec3(0.0f, ALTURA_POSTE - 0.2f, BRACO_POSTE);
}

std::vector<glm::vec4> Cena_LuzesLampadas()
{
    std::vector<glm::vec4> luzes;
    for (const Movel& m : g_Moveis)
        if (m.tipo == LUMINARIA && !m.desligado && (int)luzes.size() < MAX_LAMPADAS)
        {
            glm::vec4 p = MatrizDoMovel(m) * glm::vec4(0.0f, g_AlturaLampada, 0.0f, 1.0f);
            luzes.push_back(glm::vec4(p.x, p.y, p.z, 1.0f));
        }
    for (const Poste& p : g_Postes)
    {
        float brilho = BrilhoPoste(p);
        if (brilho > 0.02f && (int)luzes.size() < MAX_LAMPADAS)
            luzes.push_back(glm::vec4(LampadaPoste(p), FORCA_POSTE * brilho));
    }
    return luzes;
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

    // Sol de dia (nasce a leste, +x, e se põe a oeste, -x); lua à noite
    glm::vec3 direcao = Cena_DirecaoLuz(), cor;
    if (e > -0.05f)
    {
        glm::vec3 branco(1.0f, 0.95f, 0.85f), laranja(1.0f, 0.55f, 0.30f);
        cor = glm::mix(laranja, branco, Suave(0.0f, 0.4f, e)) * Suave(-0.05f, 0.12f, e);
    }
    else
        cor = glm::vec3(0.10f, 0.12f, 0.22f); // lua: luz fraca e azulada

    glm::vec3 ambiente = glm::mix(glm::vec3(0.06f, 0.07f, 0.12f), glm::vec3(0.22f, 0.24f, 0.28f), Suave(-0.15f, 0.3f, e));

    // As lâmpadas brilham mais à noite (quando faz mais diferença). Todas
    // têm a mesma cor; cada luminária acesa é uma luz pontual.
    glm::vec3 lampada = glm::vec3(1.0f, 0.75f, 0.45f) * (e > 0.0f ? 1.0f : 2.2f);

    std::vector<glm::vec4> luzes = Cena_LuzesLampadas();
    glm::vec4 posicoes[MAX_LAMPADAS];
    for (size_t i = 0; i < luzes.size(); ++i)
        posicoes[i] = luzes[i];

    glUniform4f(g_sun_direction_uniform, direcao.x, direcao.y, direcao.z, 0.0f);
    glUniform3f(g_sun_color_uniform, cor.x, cor.y, cor.z);
    glUniform3f(g_ambient_color_uniform, ambiente.x, ambiente.y, ambiente.z);
    glUniform1i(g_lamp_count_uniform, (GLint)luzes.size());
    if (!luzes.empty())
        glUniform4fv(g_lamp_position_uniform, (GLsizei)luzes.size(), glm::value_ptr(posicoes[0]));
    glUniform3f(g_lamp_color_uniform, lampada.x, lampada.y, lampada.z);
    glUniform1f(g_time_uniform, g_TempoCena);
    glm::vec3 ceu = Cena_CorCeu();
    glUniform3f(g_fog_color_uniform, ceu.r, ceu.g, ceu.b);
    glUniform1i(g_tv_on_uniform, 0); // cada TV envia o seu estado (DesenharMovel)
    glUniform1i(g_farol_count_uniform, 0); // faróis só na corrida
}

ParametrosCeu Cena_ParametrosCeu()
{
    float elevacao, azimute;
    Cena_InfoSol(elevacao, azimute);

    // Pesos de cada panorama, conforme a altura do sol
    float dia   = Suave(0.08f, 0.35f, elevacao);
    float noite = 1.0f - Suave(-0.18f, 0.02f, elevacao);
    float tarde = std::max(0.0f, 1.0f - dia - noite);
    float soma  = dia + tarde + noite;

    // Giro de cada panorama (fração de volta): o sol pintado na foto
    // (coluna U_SOL, medida por tools/preparar_texturas_ambiente.py) fica na
    // direção do sol da cena. Como o sol anda ao longo do dia, as nuvens
    // andam junto. As estrelas dão uma volta por dia do jogo.
    const float U_SOL_DIA = 0.499f, U_SOL_ENTARDECER = 0.500f;
    float volta_sol = azimute / (2.0f * PI);

    ParametrosCeu c;
    c.pesos     = glm::vec3(dia, tarde, noite) / soma;
    c.giros     = glm::vec3(U_SOL_DIA - volta_sol, U_SOL_ENTARDECER - volta_sol, Relogio_MinutosTotais() / (24.0f * 60.0f));
    c.horizonte = Cena_CorCeu();
    c.nevoa     = 0.0f;
    return c;
}

glm::vec3 Cena_DirecaoLuz()
{
    float e = ElevacaoSol();
    float a = (HoraDoDia() - 6.0f) / 12.0f * PI; // 0 ao nascer, pi ao pôr do sol
    if (e > -0.05f)
        return glm::vec3(std::cos(a), std::max(e, 0.05f), -0.45f);
    return glm::vec3(0.3f, 1.0f, 0.4f);
}

void Cena_InfoSol(float& elevacao, float& azimute)
{
    elevacao = ElevacaoSol();
    float a = (HoraDoDia() - 6.0f) / 12.0f * PI; // mesma conta de EnviarIluminacao
    azimute = std::atan2(-0.45f, std::cos(a));
}

// Cor (sRGB) dos materiais com base_color, convertida para o espaço linear
static void CorBase(glm::vec3 c)
{
    glm::vec3 l = glm::pow(c, glm::vec3(2.2f));
    glUniform3f(g_base_color_uniform, l.r, l.g, l.b);
}

static void DesenharPostes()
{
    for (const Poste& p : g_Postes)
    {
        glm::mat4 M = Matrix_Translate(p.base.x, p.base.y, p.base.z);

        // Haste, braço e base de aço galvanizado (textura MAT_ACO)
        CorBase(glm::vec3(0.55f, 0.57f, 0.60f));
        Caixa(M, MAT_ACO, glm::vec3(-0.16f, 0.0f, -0.16f), glm::vec3(0.16f, 0.35f, 0.16f));
        Caixa(M, MAT_ACO, glm::vec3(-0.07f, 0.0f, -0.07f), glm::vec3(0.07f, ALTURA_POSTE, 0.07f));
        Caixa(M, MAT_ACO, glm::vec3(-0.04f, ALTURA_POSTE - 0.12f, 0.0f), glm::vec3(0.04f, ALTURA_POSTE - 0.04f, BRACO_POSTE + 0.2f));

        // Luminária: carcaça escura e a lâmpada embaixo, que brilha (cor
        // própria, sem depender da iluminação) quando o poste está aceso
        CorBase(glm::vec3(0.22f, 0.23f, 0.25f));
        Caixa(M, MAT_PINTURA, glm::vec3(-0.17f, ALTURA_POSTE - 0.2f, BRACO_POSTE - 0.3f),
                              glm::vec3( 0.17f, ALTURA_POSTE - 0.05f, BRACO_POSTE + 0.3f));
        float brilho = BrilhoPoste(p);
        glm::vec3 lampada = glm::mix(glm::vec3(0.75f, 0.74f, 0.70f), glm::vec3(1.0f, 0.86f, 0.55f), brilho);
        glm::vec3 l = glm::pow(lampada, glm::vec3(2.2f));
        if (brilho > 0.02f)
            glUniform4f(g_highlight_uniform, l.r, l.g, l.b, 1.0f);
        else
            CorBase(lampada);
        Caixa(M, brilho > 0.02f ? MAT_UI : MAT_PINTURA,
              glm::vec3(-0.12f, ALTURA_POSTE - 0.24f, BRACO_POSTE - 0.22f),
              glm::vec3( 0.12f, ALTURA_POSTE - 0.2f,  BRACO_POSTE + 0.22f));
        glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
    }
}

void Cena_Desenhar()
{
    EnviarIluminacao();

    DesenharCasa();
    DesenharPortas();
    DesenharPlantas();
    DesenharPostes();

    // Vizinhança (à noite, parte das janelas das casas fica acesa)
    float elevacao, azimute;
    Cena_InfoSol(elevacao, azimute);
    g_CenarioNoite = (elevacao < 0.02f);
    DesenharVizinhanca();

    // Sombras de contato embaixo das plantas e dos móveis que ficam no chão
    for (const Planta& p : g_Plantas)
        if (Cena_CaixaVisivel(CaixaPlanta(p)) && glm::length(p.posicao - g_PosicaoCamera) < 45.0f)
            Cena_DesenharSombra(p.posicao.x, p.posicao.z, 0.22f * p.altura, 0.22f * p.altura);
    for (const Poste& p : g_Postes)
        Cena_DesenharSombra(p.base.x, p.base.z, 0.3f, 0.3f);
    for (const Movel& m : g_Moveis)
    {
        if (m.posicao.y > 0.01f || Cena_EhEnfeite(m.tipo))
            continue;
        AABB c = Cena_AABBDoMovel(m);
        glm::vec3 centro = (c.min + c.max) * 0.5f;
        glm::vec3 tam    = c.max - c.min;
        Cena_DesenharSombra(centro.x, centro.z, 0.62f * tam.x + 0.08f, 0.62f * tam.z + 0.08f);
    }

    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        // Destaque do móvel selecionado no modo decoração
        if ((int)i == g_MovelDestacado)
        {
            if (g_DestaqueValido) glUniform4f(g_highlight_uniform, 0.2f, 1.0f, 0.3f, 0.35f);
            else                  glUniform4f(g_highlight_uniform, 1.0f, 0.15f, 0.1f, 0.5f);
        }
        DesenharMovel(g_Moveis[i], (int)i == g_MovelDestacado);
        glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
    }
}

// ---------------------------------------------------------------------------
// Interação: onde o personagem fica para usar cada móvel (coordenadas locais
// do móvel; a frente do móvel é +z). "rotacao" é relativa ao móvel: 0 = o
// personagem olha para +z, pi = olha para o móvel (-z).

InfoInteracao Cena_InfoInteracao(int indice, bool deitar)
{
    // Os pontos são calculados a partir da caixa do modelo 3D: o personagem
    // para um pouco à frente do móvel; para sentar ou deitar, a pose fica
    // sobre o assento ou o colchão.
    const Movel& m = g_Moveis[indice];
    const AABB&  c = g_CaixaLocal[m.tipo];
    float frente = c.max.z;
    float fundo  = c.min.z;

    glm::vec3 aprox(0.0f, 0.0f, frente + 0.45f);
    glm::vec3 pose = aprox;
    float rot = PI; // olhando para o móvel

    switch (m.tipo)
    {
        // Sentar: pose.y é a altura do assento (medida nos modelos 3D); o
        // personagem apoia o quadril sobre ela (veja Personagem_Desenhar)
        case CADEIRA:
            pose = glm::vec3(0.0f, 0.48f, fundo + 0.5f * (frente - fundo)); rot = 0.0f; break;
        case SOFA:
            // O assento do sofá é fundo (vai até a frente do modelo): se a
            // bacia ficasse no meio dele, as canelas (que descem ~0.28 m à
            // frente da bacia na animação) atravessariam o estofado. A bacia
            // fica então a 0.25 m da borda da frente, com as pernas para fora.
            pose = glm::vec3(0.0f, 0.46f, frente - 0.25f); rot = 0.0f;
            // Cochilar: deitada ao comprido no assento, com os pés numa
            // ponta do sofá e a cabeça na outra (o corpo deitado vai para o
            // -z da personagem; girada -90 graus, isso é o +x do sofá)
            if (deitar)
            {
                pose = glm::vec3(c.min.x + 0.15f, 0.44f, fundo + 0.58f * (frente - fundo));
                rot  = -PI / 2.0f;
            }
            break;
        case VASO_SANITARIO:
            pose = glm::vec3(0.0f, 0.46f, fundo + 0.6f * (frente - fundo)); rot = 0.0f; break;
        case CAMA: // deitado de costas, pés perto do pé da cama
            pose = glm::vec3(0.0f, g_AlturaColchao, frente - 0.3f); rot = 0.0f; break;
        case CARRO: // em pé, ao lado da porta do motorista
            aprox = pose = glm::vec3(1.35f, 0.0f, 0.3f); rot = -PI / 2.0f; break;
        case LIXO: // perto o bastante para alcançar o chão agachando; "pose" = o lixo
            aprox = glm::vec3(0.0f, 0.0f, 0.42f); pose = glm::vec3(0.0f); break;
        case LIXEIRA: // ao alcance do braço
            aprox = glm::vec3(0.0f, 0.0f, 0.55f); pose = glm::vec3(0.0f); break;
        case CHUVEIRO: // entra no box e fica de frente para a entrada
            pose = glm::vec3(0.0f, 0.07f, -0.02f); rot = 0.0f; break;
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

// Caixa de cada tipo de móvel em coordenadas locais (calculada a partir dos
// modelos 3D em PrepararModelos()).
static AABB AABBLocal(TipoMovel tipo)
{
    return g_CaixaLocal[tipo];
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

unsigned Cena_VersaoCenario() { return g_VersaoCenario; }

bool Cena_EsferaColide(glm::vec3 centro, float raio, int ignorar)
{
    return Cena_EsferaColideFixos(centro, raio) || Cena_EsferaColideMoveis(centro, raio, ignorar);
}

// Caixas dos móveis (e portas travadas) guardadas durante o cálculo de caminho
struct CaixaCache { AABB caixa; int indice; }; // indice = -1: porta travada
static std::vector<CaixaCache> g_CacheColisao;
static bool g_UsarCacheColisao = false;

void Cena_ComecarCacheColisao()
{
    g_CacheColisao.clear();
    for (int i = 0; i < (int)g_Portas.size(); ++i)
        if (Cena_PortaTravada(i))
            g_CacheColisao.push_back({ VaoDaPorta(g_Portas[i], 0.1f), -1 });
    for (size_t i = 0; i < g_Moveis.size(); ++i)
        if (!Cena_EhEnfeite(g_Moveis[i].tipo))
            g_CacheColisao.push_back({ Cena_AABBDoMovel(g_Moveis[i]), (int)i });
    g_UsarCacheColisao = true;
}

void Cena_TerminarCacheColisao()
{
    g_UsarCacheColisao = false;
}

bool Cena_EsferaColideMoveis(glm::vec3 centro, float raio, int ignorar)
{
    if (g_UsarCacheColisao)
    {
        for (const CaixaCache& c : g_CacheColisao)
            if (c.indice != ignorar && Intersecao_Esfera_AABB(centro, raio, c.caixa))
                return true;
        return false;
    }

    for (int i = 0; i < (int)g_Portas.size(); ++i)
        if (Cena_PortaTravada(i) && Intersecao_Esfera_AABB(centro, raio, VaoDaPorta(g_Portas[i], 0.1f)))
            return true;

    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        if ((int)i == ignorar || Cena_EhEnfeite(g_Moveis[i].tipo))
            continue;
        if (Intersecao_Esfera_AABB(centro, raio, Cena_AABBDoMovel(g_Moveis[i])))
            return true;
    }
    return false;
}

bool Cena_EsferaColideFixos(glm::vec3 centro, float raio)
{
    for (const PecaCasa& p : g_PecasCasa)
        if (p.solida && Intersecao_Esfera_AABB(centro, raio, p.caixa))
            return true;

    for (const Poste& p : g_Postes)
    {
        AABB haste = { p.base + glm::vec3(-0.09f, 0.0f, -0.09f), p.base + glm::vec3(0.09f, ALTURA_POSTE, 0.09f) };
        if (Intersecao_Esfera_AABB(centro, raio, haste))
            return true;
    }

    for (const Adereco& ad : g_Aderecos)
        if (Intersecao_Esfera_AABB(centro, raio, ad.caixa))
            return true;

    for (const Planta& p : g_Plantas)
    {
        AABB base = { p.posicao - glm::vec3(p.raio_colisao, 0.0f, p.raio_colisao),
                      p.posicao + glm::vec3(p.raio_colisao, p.altura, p.raio_colisao) };
        if (Intersecao_Esfera_AABB(centro, raio, base))
            return true;
    }
    return false;
}

bool Cena_PosicaoValida(int indice)
{
    const Movel& m = g_Moveis[indice];

    // Encolhemos um pouco a caixa, para que encostar em algo seja permitido.
    AABB a = Cena_AABBDoMovel(m);
    a.min += glm::vec3(0.01f);
    a.max -= glm::vec3(0.01f);

    // Enfeites ficam apoiados em cima de outros móveis (ou no chão): só
    // precisam estar dentro da casa e fora das paredes
    if (Cena_EhEnfeite(m.tipo))
    {
        if (a.min.x < AREA_INTERNA.min.x || a.max.x > AREA_INTERNA.max.x ||
            a.min.z < AREA_INTERNA.min.z || a.max.z > AREA_INTERNA.max.z)
            return false;
        for (const PecaCasa& p : g_PecasCasa)
            if (p.solida && Intersecao_AABB_AABB(a, p.caixa))
                return false;
        return true;
    }

    // Precisa estar dentro da casa
    if (a.min.x < AREA_INTERNA.min.x || a.max.x > AREA_INTERNA.max.x ||
        a.min.z < AREA_INTERNA.min.z || a.max.z > AREA_INTERNA.max.z)
        return false;

    for (const PecaCasa& p : g_PecasCasa)
        if (p.solida && Intersecao_AABB_AABB(a, p.caixa))
            return false;

    // O vão da porta em si (entre os batentes) não pode ser ocupado. Na
    // frente da porta pode: a porta então não abre (veja AnguloMaximo).
    for (const Porta& p : g_Portas)
        if (Intersecao_AABB_AABB(a, VaoDaPorta(p, 0.1f)))
            return false;

    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        if ((int)i == indice || Cena_EhEnfeite(g_Moveis[i].tipo))
            continue;
        if (Intersecao_AABB_AABB(a, Cena_AABBDoMovel(g_Moveis[i])))
            return false;
    }

    // Móveis usados pelo personagem: o ponto onde ele fica para usar o
    // móvel precisa estar dentro da casa e longe das paredes. Senão (ex:
    // geladeira virada para a parede) o personagem teria que usá-lo através
    // da parede, ou de fora da casa.
    if (m.tipo != MESA && m.tipo != CARRO)
    {
        glm::vec3 p = Cena_InfoInteracao(indice).aproximacao;
        const float raio = 0.2f; // um pouco menor que o do personagem (0.25)
        if (p.x - raio < AREA_INTERNA.min.x || p.x + raio > AREA_INTERNA.max.x ||
            p.z - raio < AREA_INTERNA.min.z || p.z + raio > AREA_INTERNA.max.z)
            return false;
        for (const PecaCasa& pc : g_PecasCasa)
            if (pc.solida && Intersecao_Esfera_AABB(glm::vec3(p.x, 0.5f, p.z), raio, pc.caixa))
                return false;
    }
    return true;
}

float Cena_AlturaApoio(float x, float z, int ignorar)
{
    float altura = 0.0f;
    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        if ((int)i == ignorar || Cena_EhEnfeite(g_Moveis[i].tipo) || g_Moveis[i].tipo == LUMINARIA)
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
    for (int i = 0; i < (int)g_Portas.size(); ++i)
        if (Cena_PortaTravada(i) && Intersecao_Raio_AABB(r, VaoDaPorta(g_Portas[i], 0.1f), t) && t < melhor)
            melhor = t;
    return melhor;
}
