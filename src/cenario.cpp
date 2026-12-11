// Objetos de cenário: casas vizinhas, árvores 3D, arbustos, cercas, pedras,
// caixa de correio, banco, hidrante, lixeira, canteiro e outdoor. Veja
// cenario.h.
//
// Cada objeto é um modelo hierárquico simples: as peças são posicionadas
// relativas à matriz M do objeto (caixas = cube.obj, esferas = sphere.obj).
// As texturas são camadas do texture array, tingidas pela cor da peça
// (uniform base_color), então a mesma imagem serve para casas e árvores de
// cores diferentes.

#include <cmath>
#include <algorithm>
#include <glm/glm.hpp>

#include "cenario.h"
#include "cena.h"     // inclui glad; desenho de caixas, esferas e sombras
#include "matrices.h"

static const float PI = 3.14159265f;

// ---------------------------------------------------------------------------
// Auxiliares

// Cor (sRGB) das peças com base_color, convertida para o espaço linear
static void Cor(glm::vec3 c)
{
    glm::vec3 l = glm::pow(c, glm::vec3(2.2f));
    glUniform3f(g_base_color_uniform, l.r, l.g, l.b);
}

static void Caixa(const glm::mat4& M, int material, glm::vec3 a, glm::vec3 b)
{
    Cena_DesenharCaixa(M, material, glm::min(a, b), glm::max(a, b));
}

static void Esfera(const glm::mat4& M, int material, glm::vec3 centro, glm::vec3 raios)
{
    Cena_DesenharObjeto("the_sphere", M * Matrix_Translate(centro.x, centro.y, centro.z)
                                        * Matrix_Scale(raios.x, raios.y, raios.z), material);
}

// Sombra de contato no chão, embaixo da origem do objeto
static void Sombra(const glm::mat4& M, float rx, float rz)
{
    Cena_DesenharSombra(M[3].x, M[3].z, rx, rz);
}

// Número pseudoaleatório (0 a 1) a partir da semente do objeto e de um índice
static float Hash(float semente, int k)
{
    float x = std::sin(semente * 127.1f + k * 311.7f) * 43758.5453f;
    return x - std::floor(x);
}

// Luz acesa (cor própria, sem iluminação): material MAT_UI com a cor no
// uniform "highlight" (como os faróis dos carros)
static void Brilho(glm::vec3 c)
{
    glm::vec3 l = glm::pow(c, glm::vec3(2.2f));
    glUniform4f(g_highlight_uniform, l.r, l.g, l.b, 1.0f);
}

static void SemBrilho()
{
    glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
}

// ---------------------------------------------------------------------------
// Casas

static const float ALTURA_ANDAR = 2.8f;
static const glm::vec3 BRANCO_MOLDURA(0.93f, 0.92f, 0.88f);

// À noite, parte das janelas das casas fica acesa (alguém em casa)
bool g_CenarioNoite = false;

// Janela na parede: "M" já está na face da parede, com +z para fora e
// (x, y) no plano da parede. Vidro, moldura branca e uma travessa no meio.
static void Janela(const glm::mat4& M, float largura, float altura, bool acesa, bool moldura)
{
    float w = largura / 2.0f, h = altura / 2.0f, m = 0.07f; // m = largura da moldura
    if (acesa)
    {
        Brilho(glm::vec3(1.0f, 0.82f, 0.52f) * 0.85f);
        Caixa(M, MAT_UI, glm::vec3(-w, -h, 0.0f), glm::vec3(w, h, 0.03f));
        SemBrilho();
    }
    else
    {
        Cor(glm::vec3(0.30f, 0.40f, 0.50f));
        Caixa(M, MAT_VIDRO, glm::vec3(-w, -h, 0.0f), glm::vec3(w, h, 0.03f));
    }
    if (!moldura)
        return;
    Cor(BRANCO_MOLDURA);
    Caixa(M, MAT_TABUAS, glm::vec3(-w - m, -h - m, 0.0f), glm::vec3(w + m, -h, 0.08f)); // peitoril
    Caixa(M, MAT_TABUAS, glm::vec3(-w - m,  h,     0.0f), glm::vec3(w + m, h + m, 0.06f));
    Caixa(M, MAT_TABUAS, glm::vec3(-w - m, -h,     0.0f), glm::vec3(-w, h, 0.06f));
    Caixa(M, MAT_TABUAS, glm::vec3( w,     -h,     0.0f), glm::vec3(w + m, h, 0.06f));
    Caixa(M, MAT_TABUAS, glm::vec3(-0.025f, -h,    0.0f), glm::vec3(0.025f, h, 0.05f)); // travessa
}

glm::vec3 Cenario_TamanhoCasa(const EstiloCasa& e)
{
    float H = ALTURA_ANDAR * e.andares;
    return glm::vec3(e.largura / 2.0f + 0.4f, H + e.profundidade / 2.0f + 0.3f, e.profundidade / 2.0f + 0.7f);
}

void Cenario_Casa(const glm::mat4& M, const EstiloCasa& e, bool detalhes)
{
    const float W = e.largura, D = e.profundidade;
    const float H = ALTURA_ANDAR * e.andares;
    const float r2 = std::sqrt(2.0f);

    // Paredes (um bloco) sobre uma fundação de concreto
    int material = (e.parede == PAREDE_TIJOLO) ? MAT_PAREDE_TIJOLO :
                   (e.parede == PAREDE_TABUAS) ? MAT_TABUAS : MAT_REBOCO;
    Cor(glm::vec3(0.62f, 0.62f, 0.60f));
    Caixa(M, MAT_CONCRETO, glm::vec3(-W / 2 - 0.06f, 0.0f, -D / 2 - 0.06f), glm::vec3(W / 2 + 0.06f, 0.3f, D / 2 + 0.06f));
    Cor(e.cor_parede);
    Caixa(M, material, glm::vec3(-W / 2, 0.3f, -D / 2), glm::vec3(W / 2, H, D / 2));

    // Empenas (os triângulos das laterais do telhado): um prisma de base
    // quadrada girado 45 graus em torno de x, com a diagonal = D. A metade
    // de baixo fica escondida dentro das paredes.
    float lado = D / r2;
    glm::mat4 E = M * Matrix_Translate(0.0f, H, 0.0f) * Matrix_Rotate_X(PI / 4.0f);
    Caixa(E, material, glm::vec3(-W / 2, -lado / 2, -lado / 2), glm::vec3(W / 2, lado / 2, lado / 2));

    // Telhado: duas placas inclinadas a 45 graus, da cumeeira até um pouco
    // além das paredes (beiral)
    const float beiral = 0.4f;
    float comprimento = (D / 2 + beiral) * r2;
    glm::vec3 cumeeira(0.0f, H + D / 2, 0.0f);
    Cor(e.cor_telhado);
    for (int s = -1; s <= 1; s += 2)
    {
        glm::vec3 descida = glm::vec3(0.0f, -1.0f, (float)s) / r2;        // da cumeeira para o beiral
        glm::vec3 normal  = glm::vec3(0.0f,  1.0f, (float)s) / r2;        // para fora do telhado
        glm::vec3 c = cumeeira + descida * (comprimento / 2.0f) + normal * 0.07f;
        glm::mat4 T = M * Matrix_Translate(c.x, c.y, c.z) * Matrix_Rotate_X(s * PI / 4.0f);
        Caixa(T, MAT_TELHA, glm::vec3(-W / 2 - beiral, -0.07f, -comprimento / 2), glm::vec3(W / 2 + beiral, 0.07f, comprimento / 2));
    }
    // Cumeeira (arremate no topo)
    Caixa(M, MAT_TELHA, glm::vec3(-W / 2 - beiral, H + D / 2 - 0.02f, -0.12f), glm::vec3(W / 2 + beiral, H + D / 2 + 0.16f, 0.12f));

    if (e.chamine)
    {
        Caixa(M, MAT_PAREDE_TIJOLO, glm::vec3(W / 4 - 0.35f, H, -D / 4 - 0.35f), glm::vec3(W / 4 + 0.35f, H + D / 2 + 0.7f, -D / 4 + 0.35f));
        Cor(glm::vec3(0.35f, 0.35f, 0.36f));
        Caixa(M, MAT_CONCRETO, glm::vec3(W / 4 - 0.42f, H + D / 2 + 0.7f, -D / 4 - 0.42f), glm::vec3(W / 4 + 0.42f, H + D / 2 + 0.82f, -D / 4 + 0.42f));
    }

    // Faixa branca entre os andares
    if (e.andares > 1)
    {
        Cor(BRANCO_MOLDURA);
        Caixa(M, MAT_TABUAS, glm::vec3(-W / 2 - 0.04f, ALTURA_ANDAR - 0.1f, -D / 2 - 0.04f), glm::vec3(W / 2 + 0.04f, ALTURA_ANDAR + 0.05f, D / 2 + 0.04f));
    }

    // Porta da frente (+z), com degrau e maçaneta. Com garagem, a porta vai
    // para a esquerda e a garagem fica à direita.
    float x_porta = e.garagem ? -W / 4 : 0.0f;
    glm::mat4 F = M * Matrix_Translate(0.0f, 0.0f, D / 2); // face da frente
    Cor(glm::vec3(0.66f, 0.66f, 0.64f));
    Caixa(F, MAT_CONCRETO, glm::vec3(x_porta - 0.8f, 0.0f, 0.0f), glm::vec3(x_porta + 0.8f, 0.32f, 0.7f));
    Cor(e.cor_porta);
    Caixa(F, MAT_MADEIRA_PINTADA, glm::vec3(x_porta - 0.5f, 0.32f, 0.0f), glm::vec3(x_porta + 0.5f, 2.4f, 0.06f));
    Cor(BRANCO_MOLDURA);
    Caixa(F, MAT_TABUAS, glm::vec3(x_porta - 0.6f, 2.4f, 0.0f), glm::vec3(x_porta + 0.6f, 2.5f, 0.08f));
    Caixa(F, MAT_METAL, glm::vec3(x_porta + 0.32f, 1.25f, 0.06f), glm::vec3(x_porta + 0.4f, 1.33f, 0.12f));

    if (e.garagem)
    {
        // Porta de garagem de aço, com frisos horizontais
        float x0 = W / 4 - 1.3f, x1 = W / 4 + 1.3f;
        Cor(glm::vec3(0.82f, 0.82f, 0.80f));
        Caixa(F, MAT_ACO, glm::vec3(x0, 0.3f, 0.0f), glm::vec3(x1, 2.5f, 0.05f));
        Cor(glm::vec3(0.62f, 0.62f, 0.60f));
        for (int i = 1; i < 5; ++i)
        {
            float y = 0.3f + 0.44f * i;
            Caixa(F, MAT_ACO, glm::vec3(x0, y - 0.02f, 0.0f), glm::vec3(x1, y + 0.02f, 0.07f));
        }
        // Entrada da garagem (concreto até a frente do lote)
        Caixa(F, MAT_CONCRETO, glm::vec3(x0 - 0.2f, 0.0f, 0.0f), glm::vec3(x1 + 0.2f, 0.03f, 3.5f));
    }

    // Janelas: térreo na frente (onde não há porta nem garagem), andar de
    // cima na frente, fundos e laterais. À noite, algumas ficam acesas.
    bool noite = g_CenarioNoite;
    int n = 0;
    auto janela = [&](const glm::mat4& face, float x, float y, float largura, float altura) {
        bool acesa = noite && Hash(W * 3.1f + D, n++) < 0.55f;
        Janela(face * Matrix_Translate(x, y, 0.0f), largura, altura, acesa, detalhes);
    };
    glm::mat4 Tr = M * Matrix_Rotate_Y(PI) * Matrix_Translate(0.0f, 0.0f, D / 2);       // fundos
    glm::mat4 Ld = M * Matrix_Rotate_Y(PI / 2) * Matrix_Translate(0.0f, 0.0f, W / 2);   // lado +x
    glm::mat4 Le = M * Matrix_Rotate_Y(-PI / 2) * Matrix_Translate(0.0f, 0.0f, W / 2);  // lado -x
    if (e.garagem)
        janela(F, -W / 4 - 1.6f, 1.5f, 1.0f, 1.2f);
    else
        for (int s = -1; s <= 1; s += 2)
            janela(F, s * W / 3.2f, 1.5f, 1.3f, 1.2f);
    for (int andar = 0; andar < e.andares; ++andar)
    {
        float y = andar * ALTURA_ANDAR + 1.5f;
        if (andar > 0)
            for (int i = -1; i <= 1; ++i)
                janela(F, i * W / 3.2f, y, 1.1f, 1.1f);
        for (int s = -1; s <= 1; s += 2)
            janela(Tr, s * W / 3.5f, y, 1.2f, 1.1f);
        janela(Ld, 0.0f, y, 1.2f, 1.1f);
        janela(Le, 0.0f, y, 1.2f, 1.1f);
    }
}

// ---------------------------------------------------------------------------
// Vegetação

static glm::vec3 VerdeFolha(float semente)
{
    return glm::mix(glm::vec3(0.34f, 0.50f, 0.20f), glm::vec3(0.20f, 0.40f, 0.16f), Hash(semente, 1));
}

void Cenario_Arvore(const glm::mat4& M, float altura, int tipo, float semente)
{
    float h = altura;
    Sombra(M, 0.26f * h, 0.26f * h);
    Cor(glm::vec3(0.46f, 0.34f, 0.25f));

    if (tipo == 1)
    {
        // Pinheiro: tronco fino e "andares" de galhos cada vez menores
        // (esferas bem achatadas), com uma ponta no alto
        Caixa(M, MAT_CASCA, glm::vec3(-0.12f, 0.0f, -0.12f), glm::vec3(0.12f, 0.45f * h, 0.12f));
        Cor(glm::mix(glm::vec3(0.14f, 0.30f, 0.15f), glm::vec3(0.10f, 0.24f, 0.13f), Hash(semente, 2)));
        for (int i = 0; i < 4; ++i)
        {
            float r = 0.27f * h * (1.0f - 0.2f * i);
            Esfera(M, MAT_FOLHAS, glm::vec3(0.0f, (0.24f + 0.17f * i) * h, 0.0f), glm::vec3(r, 0.13f * h, r));
        }
        Esfera(M, MAT_FOLHAS, glm::vec3(0.0f, 0.9f * h, 0.0f), glm::vec3(0.07f * h, 0.12f * h, 0.07f * h));
        return;
    }

    // Copa redonda: tronco, dois galhos e uma copa feita de uma esfera
    // grande com outras menores em volta (cada árvore com a sua forma)
    Caixa(M, MAT_CASCA, glm::vec3(-0.16f, 0.0f, -0.16f), glm::vec3(0.16f, 0.6f * h, 0.16f));
    for (int s = -1; s <= 1; s += 2)
    {
        glm::mat4 G = M * Matrix_Translate(0.0f, 0.42f * h, 0.0f) * Matrix_Rotate_Y(Hash(semente, 3) * 3.0f)
                        * Matrix_Rotate_Z(s * 0.7f);
        Caixa(G, MAT_CASCA, glm::vec3(-0.07f, 0.0f, -0.07f), glm::vec3(0.07f, 0.22f * h, 0.07f));
    }
    float R = 0.28f * h;
    glm::vec3 centro(0.0f, 0.66f * h, 0.0f);
    Cor(VerdeFolha(semente));
    Esfera(M, MAT_FOLHAS, centro, glm::vec3(R, 0.85f * R, R));
    for (int i = 0; i < 5; ++i)
    {
        float a = 2.0f * PI * (i / 5.0f + 0.3f * Hash(semente, 10 + i));
        glm::vec3 c = centro + glm::vec3(0.55f * R * std::cos(a), R * (0.35f * Hash(semente, 20 + i) - 0.15f), 0.55f * R * std::sin(a));
        float r = R * (0.55f + 0.2f * Hash(semente, 30 + i));
        Esfera(M, MAT_FOLHAS, c, glm::vec3(r));
    }
}

void Cenario_Arbusto(const glm::mat4& M, float tamanho, float semente)
{
    float t = tamanho;
    Sombra(M, 0.8f * t, 0.8f * t);
    Cor(VerdeFolha(semente + 0.37f));
    Esfera(M, MAT_FOLHAS, glm::vec3(0.0f, 0.45f * t, 0.0f), glm::vec3(0.6f * t, 0.5f * t, 0.6f * t));
    for (int i = 0; i < 3; ++i)
    {
        float a = 2.0f * PI * (i / 3.0f + Hash(semente, 40 + i) * 0.2f);
        Esfera(M, MAT_FOLHAS, glm::vec3(0.4f * t * std::cos(a), 0.32f * t, 0.4f * t * std::sin(a)), glm::vec3(0.42f * t));
    }
}

void Cenario_Sebe(const glm::mat4& M, float comprimento, float altura)
{
    Cor(glm::vec3(0.22f, 0.40f, 0.17f));
    Caixa(M, MAT_FOLHAS, glm::vec3(0.0f, 0.0f, -0.4f), glm::vec3(comprimento, altura, 0.4f));
    // Topo arredondado: esferas achatadas ao longo da cerca viva
    for (float x = 0.5f; x < comprimento; x += 1.0f)
        Esfera(M, MAT_FOLHAS, glm::vec3(x, altura, 0.0f), glm::vec3(0.6f, 0.2f, 0.42f));
}

void Cenario_Pedra(const glm::mat4& M, float tamanho, float semente)
{
    float t = tamanho;
    Cor(glm::mix(glm::vec3(0.58f, 0.57f, 0.55f), glm::vec3(0.48f, 0.46f, 0.43f), Hash(semente, 5)));
    glm::mat4 R = M * Matrix_Rotate_Y(Hash(semente, 6) * 2.0f * PI);
    Esfera(R, MAT_ROCHA, glm::vec3(0.0f, 0.2f * t, 0.0f), glm::vec3(t, 0.55f * t, 0.75f * t));
    Esfera(R, MAT_ROCHA, glm::vec3(0.75f * t, 0.1f * t, 0.3f * t), glm::vec3(0.45f * t, 0.3f * t, 0.4f * t));
}

// ---------------------------------------------------------------------------
// Objetos do jardim e da rua

void Cenario_Cerca(const glm::mat4& M, float comprimento, bool ripas)
{
    Cor(BRANCO_MOLDURA);
    // Mourões a cada 2 m, duas travessas e as ripas
    for (float x = 0.0f; x <= comprimento + 1e-3f; x += 2.0f)
        Caixa(M, MAT_TABUAS, glm::vec3(x - 0.06f, 0.0f, -0.06f), glm::vec3(x + 0.06f, 1.15f, 0.06f));
    Caixa(M, MAT_TABUAS, glm::vec3(0.0f, 0.3f, 0.06f), glm::vec3(comprimento, 0.38f, 0.1f));
    Caixa(M, MAT_TABUAS, glm::vec3(0.0f, 0.8f, 0.06f), glm::vec3(comprimento, 0.88f, 0.1f));
    if (!ripas)
        return;
    for (float x = 0.12f; x < comprimento; x += 0.24f)
        Caixa(M, MAT_TABUAS, glm::vec3(x - 0.045f, 0.05f, 0.1f), glm::vec3(x + 0.045f, 1.05f, 0.13f));
}

void Cenario_CaixaCorreio(const glm::mat4& M, glm::vec3 cor)
{
    Cor(glm::vec3(0.45f, 0.33f, 0.22f));
    Caixa(M, MAT_TABUAS, glm::vec3(-0.05f, 0.0f, -0.05f), glm::vec3(0.05f, 1.0f, 0.05f));
    Cor(cor);
    Caixa(M, MAT_ACO, glm::vec3(-0.12f, 1.0f, -0.25f), glm::vec3(0.12f, 1.2f, 0.25f));
    Esfera(M, MAT_ACO, glm::vec3(0.0f, 1.2f, 0.0f), glm::vec3(0.12f, 0.08f, 0.25f)); // tampa arredondada
    Cor(glm::vec3(0.85f, 0.10f, 0.08f));
    Caixa(M, MAT_PINTURA, glm::vec3(0.12f, 1.08f, -0.05f), glm::vec3(0.14f, 1.38f, 0.0f));  // bandeirinha
    Caixa(M, MAT_PINTURA, glm::vec3(0.12f, 1.28f, 0.0f),   glm::vec3(0.14f, 1.38f, 0.14f));
}

void Cenario_Banco(const glm::mat4& M)
{
    Sombra(M, 0.9f, 0.35f);
    Cor(glm::vec3(0.25f, 0.25f, 0.27f));
    for (int s = -1; s <= 1; s += 2)
    {
        Caixa(M, MAT_ACO, glm::vec3(s * 0.7f - 0.04f, 0.0f, -0.22f), glm::vec3(s * 0.7f + 0.04f, 0.45f, 0.22f));
        Caixa(M, MAT_ACO, glm::vec3(s * 0.7f - 0.04f, 0.45f, -0.26f), glm::vec3(s * 0.7f + 0.04f, 0.95f, -0.2f));
    }
    Cor(glm::vec3(0.62f, 0.45f, 0.30f));
    for (int i = 0; i < 3; ++i) // assento: 3 ripas
        Caixa(M, MAT_TABUAS, glm::vec3(-0.85f, 0.45f, -0.22f + 0.155f * i), glm::vec3(0.85f, 0.5f, -0.1f + 0.155f * i));
    for (int i = 0; i < 2; ++i) // encosto: 2 ripas
        Caixa(M, MAT_TABUAS, glm::vec3(-0.85f, 0.6f + 0.18f * i, -0.27f), glm::vec3(0.85f, 0.72f + 0.18f * i, -0.22f));
}

void Cenario_Hidrante(const glm::mat4& M)
{
    Sombra(M, 0.25f, 0.25f);
    Cor(glm::vec3(0.80f, 0.10f, 0.08f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.18f, 0.0f, -0.18f), glm::vec3(0.18f, 0.08f, 0.18f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.12f, 0.08f, -0.12f), glm::vec3(0.12f, 0.6f, 0.12f));
    Esfera(M, MAT_PLASTICO, glm::vec3(0.0f, 0.6f, 0.0f), glm::vec3(0.13f, 0.1f, 0.13f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.22f, 0.36f, -0.05f), glm::vec3(0.22f, 0.46f, 0.05f)); // saídas laterais
    Cor(glm::vec3(0.85f, 0.75f, 0.15f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.04f, 0.68f, -0.04f), glm::vec3(0.04f, 0.74f, 0.04f));
}

void Cenario_Lixeira(const glm::mat4& M)
{
    Sombra(M, 0.35f, 0.35f);
    Cor(glm::vec3(0.18f, 0.45f, 0.22f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.28f, 0.0f, -0.28f), glm::vec3(0.28f, 0.9f, 0.28f));
    Cor(glm::vec3(0.14f, 0.36f, 0.18f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.31f, 0.9f, -0.31f), glm::vec3(0.31f, 0.97f, 0.31f));
    Caixa(M, MAT_PLASTICO, glm::vec3(-0.12f, 0.97f, -0.03f), glm::vec3(0.12f, 1.02f, 0.03f));
}

void Cenario_Canteiro(const glm::mat4& M, float largura, float profundidade, float semente)
{
    float w = largura / 2.0f, d = profundidade / 2.0f, b = 0.1f;
    // Borda de concreto
    Cor(glm::vec3(0.68f, 0.67f, 0.64f));
    Caixa(M, MAT_CONCRETO, glm::vec3(-w, 0.0f, -d), glm::vec3(w, 0.2f, -d + b));
    Caixa(M, MAT_CONCRETO, glm::vec3(-w, 0.0f, d - b), glm::vec3(w, 0.2f, d));
    Caixa(M, MAT_CONCRETO, glm::vec3(-w, 0.0f, -d), glm::vec3(-w + b, 0.2f, d));
    Caixa(M, MAT_CONCRETO, glm::vec3(w - b, 0.0f, -d), glm::vec3(w, 0.2f, d));
    // Folhagem baixa e flores coloridas
    Cor(glm::vec3(0.24f, 0.42f, 0.17f));
    Caixa(M, MAT_FOLHAS, glm::vec3(-w + b, 0.0f, -d + b), glm::vec3(w - b, 0.24f, d - b));
    static const glm::vec3 cores[] = {
        glm::vec3(0.90f, 0.15f, 0.20f), glm::vec3(0.95f, 0.85f, 0.20f), glm::vec3(0.65f, 0.30f, 0.80f),
        glm::vec3(0.95f, 0.95f, 0.95f), glm::vec3(0.98f, 0.55f, 0.15f),
    };
    int k = 0;
    for (float x = -w + 0.25f; x < w - 0.15f; x += 0.3f)
        for (float z = -d + 0.22f; z < d - 0.15f; z += 0.3f, ++k)
        {
            Cor(cores[(int)(Hash(semente, k) * 5.0f) % 5]);
            float dx = 0.08f * (Hash(semente, k + 100) - 0.5f), dz = 0.08f * (Hash(semente, k + 200) - 0.5f);
            Esfera(M, MAT_PINTURA, glm::vec3(x + dx, 0.3f, z + dz), glm::vec3(0.07f, 0.05f, 0.07f));
        }
}

void Cenario_Outdoor(const glm::mat4& M, glm::vec3 cor_fundo, glm::vec3 cor_destaque)
{
    Sombra(M, 2.6f, 0.4f);
    // Estrutura de aço e a placa de madeira
    Cor(glm::vec3(0.50f, 0.52f, 0.55f));
    for (int s = -1; s <= 1; s += 2)
        Caixa(M, MAT_ACO, glm::vec3(s * 1.8f - 0.1f, 0.0f, -0.25f), glm::vec3(s * 1.8f + 0.1f, 3.2f, -0.05f));
    Cor(glm::vec3(0.40f, 0.30f, 0.22f));
    Caixa(M, MAT_TABUAS, glm::vec3(-2.6f, 3.0f, -0.2f), glm::vec3(2.6f, 5.6f, -0.05f));
    // Anúncio: fundo colorido, uma faixa e um "logotipo" redondo
    Cor(cor_fundo);
    Caixa(M, MAT_PINTURA, glm::vec3(-2.45f, 3.15f, -0.05f), glm::vec3(2.45f, 5.45f, 0.0f));
    Cor(cor_destaque);
    Caixa(M, MAT_PINTURA, glm::vec3(-2.45f, 3.5f, 0.0f), glm::vec3(2.45f, 3.85f, 0.02f));
    Esfera(M, MAT_PINTURA, glm::vec3(1.4f, 4.6f, 0.0f), glm::vec3(0.6f, 0.6f, 0.03f));
    Cor(glm::vec3(0.95f, 0.95f, 0.93f));
    for (int i = 0; i < 3; ++i) // "texto": barras brancas
        Caixa(M, MAT_PINTURA, glm::vec3(-2.1f, 4.1f + 0.35f * i, 0.0f), glm::vec3(0.4f - 0.5f * i, 4.3f + 0.35f * i, 0.02f));
    // Passarela de manutenção
    Cor(glm::vec3(0.45f, 0.46f, 0.48f));
    Caixa(M, MAT_ACO, glm::vec3(-2.6f, 2.9f, -0.05f), glm::vec3(2.6f, 3.0f, 0.5f));
}
