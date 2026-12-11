// Sistema de partículas. Veja particulas.h.

#include <cmath>
#include <vector>
#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "particulas.h"
#include "cena.h"
#include "matrices.h"

extern GLuint g_GpuProgramID;

struct Particula
{
    TipoParticula tipo;
    glm::vec3     pos, vel;
    float         idade, vida; // segundos vividos / total
    float         semente;     // variação de tamanho e cor
};

// Como cada tipo se comporta e aparece
struct InfoTipo
{
    float     vida_min, vida_max;
    float     gravidade;   // m/s^2 (negativa = sobe, como a fumaça quente)
    float     arrasto;     // perda de velocidade por segundo (ar)
    float     tam_inicio, tam_fim; // raio (m) no começo e no fim da vida
    float     alfa;        // opacidade no começo
    glm::vec3 cor;         // sRGB
    bool      aditivo;     // soma luz (brilha) em vez de cobrir
    bool      iluminado;   // escurece com a luz da cena (fumaça à noite)
    float     borda;       // onde começa a borda suave (0 = toda suave, 1 = disco duro)
    bool      quica;       // bate no chão e quica
    float     estica;      // > 0: vira um risco na direção do movimento (gotas)
};

static const InfoTipo TIPOS[NUM_TIPOS_PARTICULA] = {
    //  vida        grav.  arrasto  tamanho        alfa  cor                              adit. ilum.  borda quica
    //  vida        grav.  arrasto  tamanho        alfa  cor                              adit. ilum.  borda quica estica
    { 0.50f, 1.1f,  9.8f,  0.5f,  0.080f, 0.025f, 1.00f, glm::vec3(1.00f, 0.62f, 0.18f), true,  false, 0.35f, true,  0.07f }, // faísca
    { 1.80f, 3.0f, -0.9f,  1.2f,  0.35f,  1.80f,  0.60f, glm::vec3(0.66f, 0.66f, 0.68f), false, true,  0.00f, false, 0.0f  }, // fumaça
    { 0.90f, 1.5f, -1.2f,  1.8f,  0.05f,  0.30f,  0.30f, glm::vec3(0.95f, 0.95f, 0.97f), false, true,  0.00f, false, 0.0f  }, // vapor
    { 0.60f, 0.9f,  9.8f,  0.2f,  0.022f, 0.020f, 0.70f, glm::vec3(0.82f, 0.90f, 1.00f), false, true,  0.30f, false, 0.05f }, // água
    { 0.25f, 0.4f,  9.8f,  0.5f,  0.028f, 0.016f, 0.60f, glm::vec3(0.85f, 0.88f, 0.94f), false, true,  0.30f, false, 0.03f }, // respingo
};

static const size_t MAX_PARTICULAS = 2000;
static std::vector<Particula> g_Particulas;
static unsigned g_Semente = 98765u;

static float Aleatorio() // [0, 1)
{
    g_Semente = g_Semente * 1664525u + 1013904223u;
    return (g_Semente >> 8) / 16777216.0f;
}

void Particulas_Emitir(TipoParticula tipo, glm::vec3 posicao, glm::vec3 velocidade, float dispersao, int quantidade)
{
    const InfoTipo& t = TIPOS[tipo];
    for (int i = 0; i < quantidade; ++i)
    {
        // Cheio: a mais velha dá lugar à nova
        if (g_Particulas.size() >= MAX_PARTICULAS)
            g_Particulas.erase(g_Particulas.begin());
        Particula p;
        p.tipo    = tipo;
        p.pos     = posicao;
        p.vel     = velocidade + dispersao * glm::vec3(Aleatorio() - 0.5f, Aleatorio() - 0.5f, Aleatorio() - 0.5f) * 2.0f;
        p.idade   = 0.0f;
        p.vida    = t.vida_min + (t.vida_max - t.vida_min) * Aleatorio();
        p.semente = Aleatorio();
        g_Particulas.push_back(p);
    }
}

void Particulas_Atualizar(float dt)
{
    for (Particula& p : g_Particulas)
    {
        const InfoTipo& t = TIPOS[p.tipo];
        p.idade += dt;
        p.vel.y -= t.gravidade * dt;
        p.vel   *= std::exp(-t.arrasto * dt);
        p.pos   += p.vel * dt;
        if (p.pos.y < 0.0f)
        {
            if (t.quica && p.vel.y < 0.0f)
            {
                p.pos.y = 0.0f;
                p.vel.y *= -0.35f; // perde energia a cada quique
                p.vel.x *= 0.6f;
                p.vel.z *= 0.6f;
            }
            else if (p.tipo == PART_AGUA)
                p.idade = p.vida; // a gota chegou no chão
        }
    }
    g_Particulas.erase(std::remove_if(g_Particulas.begin(), g_Particulas.end(),
        [](const Particula& p) { return p.idade >= p.vida; }), g_Particulas.end());
}

void Particulas_Limpar()
{
    g_Particulas.clear();
}

void Particulas_Desenhar(const glm::mat4& view)
{
    if (g_Particulas.empty() || Cena_PassoSombra())
        return;

    // Eixos da câmera no mundo (linhas da parte 3x3 da view): o quadrado
    // fica no plano formado por "direita" e "cima" da câmera
    glm::vec3 direita(view[0][0], view[1][0], view[2][0]);
    glm::vec3 cima   (view[0][1], view[1][1], view[2][1]);
    glm::vec3 frente = glm::cross(direita, cima); // aponta para a câmera
    glm::vec3 camera = glm::vec3(glm::inverse(view)[3]);

    GLint u_particula = glGetUniformLocation(g_GpuProgramID, "particula");

    // Transparentes de trás para a frente (as de trás são cobertas pelas da
    // frente); as aditivas não dependem da ordem
    std::vector<const Particula*> ordem;
    ordem.reserve(g_Particulas.size());
    for (const Particula& p : g_Particulas)
        ordem.push_back(&p);
    std::sort(ordem.begin(), ordem.end(), [&](const Particula* a, const Particula* b) {
        bool aa = TIPOS[a->tipo].aditivo, ab = TIPOS[b->tipo].aditivo;
        if (aa != ab)
            return !aa; // transparentes primeiro
        return glm::length(a->pos - camera) > glm::length(b->pos - camera);
    });

    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);   // testam a profundidade, mas não escrevem nela
    glDisable(GL_CULL_FACE);
    bool aditivo_atual = false;
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    for (const Particula* p : ordem)
    {
        const InfoTipo& t = TIPOS[p->tipo];
        if (t.aditivo != aditivo_atual)
        {
            aditivo_atual = t.aditivo;
            glBlendFunc(GL_SRC_ALPHA, aditivo_atual ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        }

        float u   = p->idade / p->vida;               // 0 no começo, 1 no fim
        float tam = glm::mix(t.tam_inicio, t.tam_fim, u) * (0.75f + 0.5f * p->semente);
        float alfa = t.alfa * (1.0f - u) * std::min(1.0f, 8.0f * u + 0.3f); // aparece rápido, some devagar

        // plane.obj: quadrado de -1 a 1 em XZ, normal +y. Colunas da matriz:
        // x -> direita, y -> para a câmera, z -> cima (o tamanho é o raio)
        glm::vec3 eixo_x = direita * tam, eixo_z = cima * tam;
        if (t.estica > 0.0f)
        {
            // Risco: o eixo "comprido" segue a velocidade vista na tela (a
            // velocidade sem a componente na direção da câmera), com o
            // comprimento que a gota percorre em "estica" segundos
            glm::vec3 v = p->vel - frente * glm::dot(p->vel, frente);
            float rapidez = glm::length(v);
            if (rapidez > 0.1f)
            {
                glm::vec3 ao_longo = v / rapidez;
                eixo_z = ao_longo * std::max(tam, 0.5f * rapidez * t.estica);
                eixo_x = glm::normalize(glm::cross(ao_longo, frente)) * tam;
            }
        }
        glm::mat4 M(1.0f);
        M[0] = glm::vec4(eixo_x, 0.0f);
        M[1] = glm::vec4(frente, 0.0f);
        M[2] = glm::vec4(eixo_z, 0.0f);
        M[3] = glm::vec4(p->pos, 1.0f);

        glm::vec3 cor = glm::pow(t.cor * (0.9f + 0.2f * p->semente), glm::vec3(2.2f)); // sRGB -> linear
        glUniform3f(g_base_color_uniform, cor.r, cor.g, cor.b);
        glUniform4f(u_particula, alfa, t.iluminado ? 1.0f : 0.0f, t.borda, 0.0f);
        Cena_DesenharObjeto("the_plane", M, MAT_PARTICULA);
    }

    glUniform4f(u_particula, 0.0f, 0.0f, 0.0f, 0.0f);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
