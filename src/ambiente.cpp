// Vida em volta da casa: trânsito na rua e bandos de pássaros. Veja ambiente.h.

#include <cmath>
#include <vector>
#include <algorithm>
#include <glm/glm.hpp>

#include "ambiente.h"
#include "cena.h"     // inclui glad
#include "corrida.h"  // modelo hierárquico do carro
#include "matrices.h"

static const float PI = 3.14159265f;

static float g_Tempo = 0.0f; // segundos desde o início (pisca e asas)

static unsigned g_Semente = 98765u;
static float Aleatorio() // [0, 1)
{
    g_Semente = g_Semente * 1664525u + 1013904223u;
    return (g_Semente >> 8) / 16777216.0f;
}

// Cor (sRGB) dos materiais com base_color, convertida para o espaço linear
static void Cor(glm::vec3 c)
{
    glm::vec3 l = glm::pow(c, glm::vec3(2.2f));
    glUniform3f(g_base_color_uniform, l.r, l.g, l.b);
}

static float Suave(float a, float b, float x)
{
    float t = std::max(0.0f, std::min(1.0f, (x - a) / (b - a)));
    return t * t * (3.0f - 2.0f * t);
}

// ---------------------------------------------------------------------------
// Trânsito
//
// A rua vai de z = 11.6 a z = 17.6, com a faixa central em z = 14.6. Mão
// de direção brasileira (pela direita): na faixa perto da calçada da casa os
// carros andam no sentido -x, e na faixa de lá no sentido +x. O carro do
// personagem fica estacionado na faixa de cá: os carros dessa faixa desviam
// dele pela esquerda (uma curva suave em z), invadindo um pouco a faixa
// contrária. Por isso, antes de desviar, eles ligam o pisca e esperam até
// não vir nenhum carro no outro sentido.

static const float FAIXA_CA     = 13.1f;  // sentido -x (perto da casa)
static const float FAIXA_LA     = 16.75f; // sentido +x
static const float DESVIO_Z     = 14.95f; // z ao passar pelo carro estacionado
static const float ZONA_DESVIO  = 10.0f;  // o desvio começa/termina a essa distância (x) do carro parado
static const float LIMITE_X     = 48.0f;  // onde os carros aparecem e somem
static const float RAIO_RODA    = 0.34f;  // mesmo do modelo do carro (corrida.cpp)

struct CarroRua
{
    int       sentido;  // +1 ou -1 (eixo x)
    float     x;
    float     vel;      // m/s (sempre >= 0, no sentido do carro)
    float     vel_max;
    float     giro;     // ângulo das rodas
    bool      freando;
    bool      liberado; // faixa de cá: já viu que não vem ninguém e pode desviar
    bool      pisca;    // pisca da esquerda ligado (vai desviar ou está desviando)
    glm::vec3 cor;
};

static std::vector<CarroRua> g_Carros;
static float g_ProximoCarro[2] = { 1.0f, 4.0f }; // segundos até o próximo carro de cada faixa

// x do carro do personagem estacionado (ou longe, se não houver)
static float XEstacionado()
{
    for (const Movel& m : g_Moveis)
        if (m.tipo == CARRO)
            return m.posicao.x;
    return 1e6f;
}

// z do carro na posição x (com o desvio do carro estacionado na faixa de cá)
static float ZDoCarro(const CarroRua& c, float x)
{
    if (c.sentido > 0)
        return FAIXA_LA;
    float d = std::fabs(x - XEstacionado());
    float desvio = 1.0f - Suave(4.0f, ZONA_DESVIO, d); // 1 perto do carro parado, 0 longe
    return FAIXA_CA + (DESVIO_Z - FAIXA_CA) * desvio;
}

static void NovoCarro(int sentido)
{
    static const glm::vec3 cores[] = {
        glm::vec3(0.15f, 0.35f, 0.80f), glm::vec3(0.95f, 0.80f, 0.15f), glm::vec3(0.20f, 0.60f, 0.30f),
        glm::vec3(0.85f, 0.85f, 0.88f), glm::vec3(0.55f, 0.20f, 0.60f), glm::vec3(0.95f, 0.45f, 0.10f),
        glm::vec3(0.10f, 0.10f, 0.12f), glm::vec3(0.60f, 0.08f, 0.10f), glm::vec3(0.45f, 0.70f, 0.85f),
    };
    float x0 = -sentido * LIMITE_X;
    // Não aparece em cima de outro carro da mesma faixa
    for (const CarroRua& c : g_Carros)
        if (c.sentido == sentido && std::fabs(c.x - x0) < 12.0f)
            return;

    CarroRua c;
    c.sentido = sentido;
    c.x       = x0;
    c.vel_max = 7.0f + 4.0f * Aleatorio(); // 25 a 40 km/h
    c.vel     = c.vel_max;
    c.giro    = 0.0f;
    c.freando = false;
    c.liberado = false;
    c.pisca    = false;
    c.cor     = cores[std::min(8, (int)(Aleatorio() * 9))];
    g_Carros.push_back(c);
}

static void AtualizarTransito(float dt, glm::vec3 personagem)
{
    for (int f = 0; f < 2; ++f)
    {
        g_ProximoCarro[f] -= dt;
        if (g_ProximoCarro[f] <= 0.0f)
        {
            NovoCarro(f == 0 ? +1 : -1);
            g_ProximoCarro[f] = 5.0f + 10.0f * Aleatorio();
        }
    }

    for (CarroRua& c : g_Carros)
    {
        // Velocidade desejada: a máxima, a não ser que haja algo à frente
        float alvo = c.vel_max;

        // Carro da frente na mesma faixa: segue a uma distância segura
        for (const CarroRua& o : g_Carros)
        {
            if (&o == &c || o.sentido != c.sentido)
                continue;
            float frente = (o.x - c.x) * c.sentido; // distância à frente (> 0)
            if (frente > 0.0f && frente < 12.0f)
            {
                if (frente < 6.0f)      alvo = 0.0f;                    // muito perto: para
                else                    alvo = std::min(alvo, o.vel * (frente - 6.0f) / 6.0f + 0.5f);
            }
        }

        // Desvio do carro estacionado (só a faixa de cá, sentido -x). O
        // desvio ocupa x em [xp - ZONA, xp + ZONA]; o carro chega pelo lado
        // de x maior.
        float xp = XEstacionado();
        c.pisca = false;
        if (c.sentido < 0)
        {
            float ate_desvio = c.x - (xp + ZONA_DESVIO + 0.5f); // distância até o começo do desvio
            bool na_zona = c.x <= xp + ZONA_DESVIO + 0.5f && c.x >= xp - ZONA_DESVIO;
            if (c.x < xp - ZONA_DESVIO)
                c.liberado = false; // já passou
            else if (ate_desvio < 15.0f)
            {
                c.pisca = true; // vai desviar (ou está desviando): pisca da esquerda
                if (!c.liberado)
                {
                    // Só desvia se não vem carro no outro sentido: nem dentro
                    // da zona do desvio, nem chegando perto dela
                    bool vem_carro = false;
                    for (const CarroRua& o : g_Carros)
                        if (o.sentido > 0 && o.x > xp - ZONA_DESVIO - 22.0f && o.x < xp + ZONA_DESVIO + 3.0f)
                            vem_carro = true;
                    if (!vem_carro || na_zona)
                        c.liberado = true;
                    else // espera parado antes do começo do desvio
                        alvo = std::min(alvo, std::max(0.0f, ate_desvio - 0.8f) * 0.9f);
                }
            }
        }
        else
        {
            // Sentido +x: se um carro da outra faixa já foi liberado para
            // desviar e ainda não terminou o desvio, espera antes da zona do
            // desvio. (Saindo parado, o carro da faixa de cá leva uns 4 s
            // para atravessar o desvio, e um carro que estava longe chegaria
            // antes disso.)
            float ate_zona = (xp - ZONA_DESVIO) - c.x;
            if (ate_zona > 0.0f && ate_zona < 22.0f)
                for (const CarroRua& o : g_Carros)
                    if (o.sentido < 0 && o.liberado && o.x >= xp - ZONA_DESVIO)
                        alvo = std::min(alvo, std::max(0.0f, ate_zona - 1.5f) * 0.9f);
        }

        // Personagem na rua, à frente do carro: para e espera
        float frente_p = (personagem.x - c.x) * c.sentido;
        if (frente_p > 1.5f && frente_p < 11.0f && std::fabs(personagem.z - ZDoCarro(c, personagem.x)) < 1.8f)
            alvo = 0.0f;

        // Acelera devagar e freia mais forte (baseado em dt)
        float dv = alvo - c.vel;
        c.vel += std::max(-7.0f * dt, std::min(2.5f * dt, dv));
        c.vel  = std::max(0.0f, c.vel);
        c.freando = (dv < -0.5f);

        c.x    += c.sentido * c.vel * dt;
        c.giro += c.vel * dt / RAIO_RODA;
    }

    g_Carros.erase(std::remove_if(g_Carros.begin(), g_Carros.end(),
        [](const CarroRua& c) { return c.x * c.sentido > LIMITE_X + 2.0f; }), g_Carros.end());
}

static void DesenharTransito()
{
    for (const CarroRua& c : g_Carros)
    {
        float z = ZDoCarro(c, c.x);
        // Direção do carro: segue a curva do desvio (derivada dz/dx)
        float dzdx = (ZDoCarro(c, c.x + 0.5f) - ZDoCarro(c, c.x - 0.5f)) / 1.0f;
        float rumo = std::atan2(c.sentido * 1.0f, c.sentido * dzdx); // modelo olha para +z
        glm::mat4 M = Matrix_Translate(c.x, 0.0f, z) * Matrix_Rotate_Y(rumo);
        Cena_DesenharSombra(c.x, z, 2.2f, 1.1f);
        Corrida_DesenharCarro(M, c.cor, c.giro, 0.0f, c.freando);

        // Pisca da esquerda (lado +x do modelo): na frente, atrás e na
        // lateral. Aceso: cor própria laranja (MAT_UI); apagado: lente âmbar.
        bool aceso = c.pisca && std::fmod(g_Tempo, 0.8f) < 0.4f;
        glm::vec3 l = aceso ? glm::pow(glm::vec3(1.0f, 0.55f, 0.05f), glm::vec3(2.2f)) : glm::vec3(0.0f);
        if (aceso)
            glUniform4f(g_highlight_uniform, l.r, l.g, l.b, 1.0f);
        else
            Cor(glm::vec3(0.55f, 0.32f, 0.08f));
        int mat = aceso ? MAT_UI : MAT_PINTURA;
        // (logo abaixo do farol e da lanterna, que ficam entre y = 0.6 e 0.76)
        Cena_DesenharCaixa(M, mat, glm::vec3(0.58f, 0.49f,  2.00f), glm::vec3(0.88f, 0.58f,  2.06f)); // frente
        Cena_DesenharCaixa(M, mat, glm::vec3(0.58f, 0.49f, -2.06f), glm::vec3(0.88f, 0.58f, -2.00f)); // atrás
        Cena_DesenharCaixa(M, mat, glm::vec3(0.90f, 0.62f,  1.25f), glm::vec3(0.94f, 0.70f,  1.45f)); // lateral
        glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
    }
}

// ---------------------------------------------------------------------------
// Pássaros: bandos em V. Cada pássaro é um modelo hierárquico:
//   corpo -> cabeça, cauda
//   corpo -> asa (parte de dentro) -> asa (parte de fora)
// As asas batem e, de tempos em tempos, o pássaro plana com elas abertas.

struct Passaro
{
    glm::vec3 deslocamento; // posição na formação, relativa ao líder
    float     fase;         // fase da batida das asas
};

struct Bando
{
    glm::vec3 inicio;
    glm::vec3 direcao;  // horizontal, normalizada
    float     vel;
    float     percorrido;
    std::vector<Passaro> passaros;
};

static std::vector<Bando> g_Bandos;
static float g_ProximoBando = 6.0f;

static void NovoBando()
{
    // Começa longe, em um ponto aleatório em volta da casa, e cruza o céu
    // passando perto dela
    float a = 2.0f * PI * Aleatorio();
    Bando b;
    b.inicio   = glm::vec3(55.0f * std::cos(a), 9.0f + 5.0f * Aleatorio(), 55.0f * std::sin(a));
    glm::vec3 alvo(-12.0f + 24.0f * Aleatorio(), b.inicio.y, -12.0f + 24.0f * Aleatorio());
    b.direcao  = glm::normalize(glm::vec3(alvo.x - b.inicio.x, 0.0f, alvo.z - b.inicio.z));
    b.vel      = 6.0f + 2.5f * Aleatorio();
    b.percorrido = 0.0f;

    // Formação em V: o líder na frente e os outros em duas linhas para trás
    glm::vec3 lado(-b.direcao.z, 0.0f, b.direcao.x);
    int n = 5 + (int)(Aleatorio() * 5);
    for (int i = 0; i < n; ++i)
    {
        int fila = (i + 1) / 2;
        float s  = (i % 2) ? 1.0f : -1.0f;
        Passaro p;
        p.deslocamento = -b.direcao * (1.3f * fila) + lado * (s * 1.1f * fila)
                       + glm::vec3(0.0f, 0.25f * (Aleatorio() - 0.5f), 0.0f);
        p.fase = 2.0f * PI * Aleatorio();
        b.passaros.push_back(p);
    }
    g_Bandos.push_back(b);
}

static void AtualizarPassaros(float dt)
{
    float elevacao, azimute;
    Cena_InfoSol(elevacao, azimute);

    g_ProximoBando -= dt;
    if (g_ProximoBando <= 0.0f)
    {
        if (elevacao > 0.08f) // só de dia
            NovoBando();
        g_ProximoBando = 12.0f + 20.0f * Aleatorio();
    }

    for (Bando& b : g_Bandos)
        b.percorrido += b.vel * dt;
    g_Bandos.erase(std::remove_if(g_Bandos.begin(), g_Bandos.end(),
        [](const Bando& b) { return b.percorrido > 120.0f; }), g_Bandos.end());
}

static void DesenharPassaro(const glm::mat4& base, float fase)
{
    // Ciclo: ~2 s batendo as asas e ~1.2 s planando (asas abertas, um pouco
    // para cima). "abertura" vai de 0 (planando) a 1 (batendo).
    float ciclo = std::fmod(g_Tempo + fase * 0.5f, 3.2f);
    float batendo = Suave(0.0f, 0.3f, ciclo) * (1.0f - Suave(1.8f, 2.1f, ciclo));
    float bate = std::sin(g_Tempo * 13.0f + fase);
    float ang  = batendo * 0.75f * bate + (1.0f - batendo) * 0.12f;
    float sobe = batendo * 0.04f * std::cos(g_Tempo * 13.0f + fase); // corpo sobe e desce com as batidas

    glm::mat4 corpo = base * Matrix_Translate(0.0f, sobe, 0.0f);

    // Corpo, cabeça e cauda (penugem escura; bico laranja)
    Cor(glm::vec3(0.22f, 0.20f, 0.19f));
    Cena_DesenharObjeto("the_sphere", corpo * Matrix_Scale(0.08f, 0.07f, 0.2f), MAT_PENUGEM);
    Cena_DesenharObjeto("the_sphere", corpo * Matrix_Translate(0.0f, 0.03f, 0.2f) * Matrix_Scale(0.055f, 0.05f, 0.06f), MAT_PENUGEM);
    Cena_DesenharCaixa(corpo, MAT_PENUGEM, glm::vec3(-0.06f, -0.01f, -0.32f), glm::vec3(0.06f, 0.0f, -0.16f));
    Cor(glm::vec3(0.90f, 0.55f, 0.10f));
    Cena_DesenharCaixa(corpo, MAT_PINTURA, glm::vec3(-0.012f, 0.02f, 0.25f), glm::vec3(0.012f, 0.035f, 0.3f));

    // Asas: a parte de dentro gira em torno do ombro; a de fora, presa na
    // ponta da de dentro, gira mais um pouco (a ponta da asa "chicoteia")
    Cor(glm::vec3(0.18f, 0.17f, 0.16f));
    for (int lado = -1; lado <= 1; lado += 2)
    {
        float s = (float)lado;
        glm::mat4 dentro = corpo * Matrix_Translate(s * 0.06f, 0.03f, 0.02f) * Matrix_Rotate_Z(s * ang);
        Cena_DesenharCaixa(dentro, MAT_PENUGEM, glm::vec3(std::min(0.0f, s * 0.24f), -0.008f, -0.09f),
                                                glm::vec3(std::max(0.0f, s * 0.24f),  0.008f,  0.09f));
        glm::mat4 fora = dentro * Matrix_Translate(s * 0.24f, 0.0f, 0.0f) * Matrix_Rotate_Z(s * 0.6f * ang);
        Cena_DesenharCaixa(fora, MAT_PENUGEM, glm::vec3(std::min(0.0f, s * 0.22f), -0.006f, -0.07f),
                                              glm::vec3(std::max(0.0f, s * 0.22f),  0.006f,  0.05f));
    }
}

static void DesenharPassaros()
{
    for (const Bando& b : g_Bandos)
    {
        glm::vec3 lider = b.inicio + b.direcao * b.percorrido;
        float rumo = std::atan2(b.direcao.x, b.direcao.z); // modelo olha para +z
        for (const Passaro& p : b.passaros)
        {
            glm::vec3 pos = lider + p.deslocamento
                          + glm::vec3(0.0f, 0.15f * std::sin(0.7f * g_Tempo + p.fase), 0.0f); // ondula de leve
            DesenharPassaro(Matrix_Translate(pos.x, pos.y, pos.z) * Matrix_Rotate_Y(rumo), p.fase);
        }
    }
}

// ---------------------------------------------------------------------------

void Ambiente_Inicializar()
{
    g_Carros.clear();
    g_Bandos.clear();
    g_ProximoCarro[0] = 1.0f;
    g_ProximoCarro[1] = 4.0f;
    g_ProximoBando = 6.0f;
    g_Tempo = 0.0f;
    // Já começa com um carro passando em cada sentido
    NovoCarro(+1);
    g_Carros.back().x = -20.0f;
    NovoCarro(-1);
    g_Carros.back().x = 25.0f;
}

void Ambiente_Atualizar(float dt, glm::vec3 posicao_personagem)
{
    g_Tempo += dt;
    AtualizarTransito(dt, posicao_personagem);
    AtualizarPassaros(dt);
}

void Ambiente_Desenhar()
{
    DesenharTransito();
    DesenharPassaros();
}
