// Animação esquelética da personagem. Veja esqueleto.h.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "esqueleto.h"
#include "cena.h" // glad, uniforms e materiais
#include "matrices.h"

struct Osso
{
    std::string nome;
    int         pai;
    glm::vec3   t, s;
    glm::vec4   q;
    glm::vec4   extra;      // rotação fixa somada à animação (pés no salto alto)
    glm::mat4   inversa_bind;
};

struct MalhaSkin
{
    std::string nome;
    int         material;
    GLuint      vao;
    GLsizei     num_indices;
};

struct Clip
{
    std::string        nome;
    float              duracao;
    int                quadros;
    std::vector<float> dados; // quadros * ossos * (t[3], q[4])
};

static std::vector<Osso>      g_Ossos;
static std::vector<int>       g_Ordem;  // ossos em ordem de cima para baixo na hierarquia
static std::vector<MalhaSkin> g_Malhas;
static std::vector<Clip>      g_Clips;
static MedidasPersonagem      g_Medidas;

static const int MAX_OSSOS = 65; // mesmo valor de shader_vertex.glsl

// ---------------------------------------------------------------------------
// Quatérnios (x, y, z, w)

static glm::vec4 QMul(const glm::vec4& a, const glm::vec4& b)
{
    return glm::vec4(a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                     a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                     a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
                     a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z);
}

// Interpolação de rotações: média normalizada pelo caminho mais curto
// (para ângulos pequenos entre quadros é praticamente igual ao slerp)
static glm::vec4 QMisturar(glm::vec4 a, glm::vec4 b, float f)
{
    if (glm::dot(a, b) < 0.0f)
        b = -b;
    return glm::normalize(a * (1.0f - f) + b * f);
}

static glm::mat4 QMatriz(const glm::vec4& q)
{
    float x = q.x, y = q.y, z = q.z, w = q.w;
    return Matrix(1 - 2 * (y * y + z * z), 2 * (x * y - z * w),     2 * (x * z + y * w),     0.0f,
                  2 * (x * y + z * w),     1 - 2 * (x * x + z * z), 2 * (y * z - x * w),     0.0f,
                  2 * (x * z - y * w),     2 * (y * z + x * w),     1 - 2 * (x * x + y * y), 0.0f,
                  0.0f,                    0.0f,                    0.0f,                    1.0f);
}

// ---------------------------------------------------------------------------
// Carregamento

template <typename T> static bool Ler(FILE* f, T* v, size_t n = 1)
{
    return fread(v, sizeof(T), n, f) == n;
}

static std::string LerNome(FILE* f)
{
    char nome[32];
    Ler(f, nome, 32);
    nome[31] = '\0';
    return nome;
}

bool Esqueleto_Carregar(const char* arquivo)
{
    FILE* f = fopen(arquivo, "rb");
    if (!f)
    {
        fprintf(stderr, "ERRO: nao abriu \"%s\".\n", arquivo);
        return false;
    }
    char magica[4];
    Ler(f, magica, 4);
    if (memcmp(magica, "SKN1", 4) != 0)
    {
        fprintf(stderr, "ERRO: \"%s\" nao e um arquivo .skin.\n", arquivo);
        fclose(f);
        return false;
    }

    // Esqueleto
    int n;
    Ler(f, &n);
    g_Ossos.resize(n);
    for (Osso& o : g_Ossos)
    {
        float t[3], q[4], s[3], m[16], e[4];
        o.nome = LerNome(f);
        Ler(f, &o.pai);
        Ler(f, t, 3); Ler(f, q, 4); Ler(f, s, 3); Ler(f, m, 16); Ler(f, e, 4);
        o.t = glm::vec3(t[0], t[1], t[2]);
        o.q = glm::vec4(q[0], q[1], q[2], q[3]);
        o.s = glm::vec3(s[0], s[1], s[2]);
        o.inversa_bind = glm::make_mat4(m); // ordem de coluna
        o.extra = glm::vec4(e[0], e[1], e[2], e[3]);
    }
    float medidas[5];
    Ler(f, medidas, 5);
    g_Medidas.altura_salto     = medidas[0];
    g_Medidas.assento_y        = medidas[1];
    g_Medidas.assento_z        = medidas[2];
    g_Medidas.velocidade_andar = medidas[3];
    g_Medidas.costas           = medidas[4];

    // Ordem de cálculo: um osso sempre depois do pai
    g_Ordem.clear();
    std::vector<char> feito(n, 0);
    while ((int)g_Ordem.size() < n)
        for (int i = 0; i < n; ++i)
            if (!feito[i] && (g_Ossos[i].pai < 0 || feito[g_Ossos[i].pai]))
            {
                feito[i] = 1;
                g_Ordem.push_back(i);
            }

    int panturrilha = Esqueleto_Osso("calf_l");
    g_Medidas.comprimento_coxa = panturrilha >= 0 ? glm::length(g_Ossos[panturrilha].t) : 0.41f;

    // Malhas: cada vértice tem posição, normal, UV, 4 ossos e 4 pesos
    int nm;
    Ler(f, &nm);
    g_Malhas.resize(nm);
    for (MalhaSkin& m : g_Malhas)
    {
        int nv, ni;
        m.nome = LerNome(f);
        Ler(f, &m.material);
        Ler(f, &nv);
        Ler(f, &ni);
        std::vector<float>  vertices((size_t)nv * 16);
        std::vector<GLuint> indices(ni);
        Ler(f, vertices.data(), vertices.size());
        Ler(f, indices.data(), indices.size());

        glGenVertexArrays(1, &m.vao);
        glBindVertexArray(m.vao);
        GLuint vbo, ebo;
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);
        const GLsizei passo = 16 * sizeof(float);
        const int     tamanho[5] = { 3, 3, 2, 4, 4 }; // posição, normal, UV, ossos, pesos
        size_t inicio = 0;
        for (int a = 0; a < 5; ++a)
        {
            glVertexAttribPointer(a, tamanho[a], GL_FLOAT, GL_FALSE, passo, (void*)(inicio * sizeof(float)));
            glEnableVertexAttribArray(a);
            inicio += tamanho[a];
        }
        glGenBuffers(1, &ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint), indices.data(), GL_STATIC_DRAW);
        glBindVertexArray(0);
        m.num_indices = ni;
    }

    // Animações
    int nc;
    Ler(f, &nc);
    g_Clips.resize(nc);
    for (Clip& c : g_Clips)
    {
        c.nome = LerNome(f);
        Ler(f, &c.duracao);
        Ler(f, &c.quadros);
        c.dados.resize((size_t)c.quadros * n * 7);
        Ler(f, c.dados.data(), c.dados.size());
    }
    fclose(f);

    GLint limite = 0;
    glGetIntegerv(GL_MAX_VERTEX_UNIFORM_COMPONENTS, &limite);
    limite /= 4;
    printf("Personagem: %d ossos, %d malhas, %d animacoes (GPU: %d vec4 de uniforms no vertex shader)\n",
           n, nm, nc, (int)limite);
    return true;
}

int Esqueleto_Clip(const char* nome)
{
    for (size_t i = 0; i < g_Clips.size(); ++i)
        if (g_Clips[i].nome == nome)
            return (int)i;
    return -1;
}

float Esqueleto_Duracao(int clip)
{
    return (clip >= 0 && clip < (int)g_Clips.size()) ? g_Clips[clip].duracao : 1.0f;
}

int Esqueleto_Osso(const char* nome)
{
    for (size_t i = 0; i < g_Ossos.size(); ++i)
        if (g_Ossos[i].nome == nome)
            return (int)i;
    return -1;
}

const MedidasPersonagem& Esqueleto_Medidas()
{
    return g_Medidas;
}

// ---------------------------------------------------------------------------
// Poses

void Esqueleto_Amostrar(int clip, float t, bool repetir, PoseEsqueleto& pose)
{
    size_t n = g_Ossos.size();
    pose.t.resize(n);
    pose.q.resize(n);
    if (clip < 0 || clip >= (int)g_Clips.size())
    {
        for (size_t i = 0; i < n; ++i)
        {
            pose.t[i] = g_Ossos[i].t;
            pose.q[i] = g_Ossos[i].q;
        }
        return;
    }

    const Clip& c = g_Clips[clip];
    if (repetir)
    {
        t = std::fmod(t, c.duracao);
        if (t < 0.0f) t += c.duracao;
    }
    else
        t = glm::clamp(t, 0.0f, c.duracao);

    // Quadros vizinhos e interpolação entre eles
    float pos = t / c.duracao * (c.quadros - 1);
    int   q0  = glm::clamp((int)std::floor(pos), 0, c.quadros - 1);
    int   q1  = std::min(q0 + 1, c.quadros - 1);
    float f   = pos - q0;
    for (size_t i = 0; i < n; ++i)
    {
        const float* a = &c.dados[((size_t)q0 * n + i) * 7];
        const float* b = &c.dados[((size_t)q1 * n + i) * 7];
        pose.t[i] = glm::mix(glm::vec3(a[0], a[1], a[2]), glm::vec3(b[0], b[1], b[2]), f);
        pose.q[i] = QMisturar(glm::vec4(a[3], a[4], a[5], a[6]), glm::vec4(b[3], b[4], b[5], b[6]), f);
    }
}

void Esqueleto_Misturar(const PoseEsqueleto& a, const PoseEsqueleto& b, float f, PoseEsqueleto& out)
{
    size_t n = a.t.size();
    out.t.resize(n);
    out.q.resize(n);
    for (size_t i = 0; i < n; ++i)
    {
        out.t[i] = glm::mix(a.t[i], b.t[i], f);
        out.q[i] = QMisturar(a.q[i], b.q[i], f);
    }
}

// ---------------------------------------------------------------------------
// Desenho

// Matrizes globais (no espaço do modelo) de todos os ossos: global = global
// do pai * local (modelo hierárquico), com os ajustes feitos no código. O
// osso raiz sobe a altura do salto alto.
static void CalcularGlobais(const PoseEsqueleto& pose, const std::vector<AjusteOsso>& ajustes,
                            std::vector<glm::mat4>& global)
{
    size_t n = g_Ossos.size();
    global.assign(n, glm::mat4(1.0f));
    for (int i : g_Ordem)
    {
        const Osso& o = g_Ossos[i];
        glm::vec4 q = QMul(pose.q[i], o.extra);
        glm::mat4 local = Matrix_Translate(pose.t[i].x, pose.t[i].y, pose.t[i].z)
                        * QMatriz(q)
                        * Matrix_Scale(o.s.x, o.s.y, o.s.z);
        global[i] = (o.pai >= 0) ? global[o.pai] * local
                                 : Matrix_Translate(0.0f, g_Medidas.altura_salto, 0.0f) * local;

        // Ajustes feitos no código: rotação em volta da articulação
        for (const AjusteOsso& a : ajustes)
            if (a.osso == i && a.angulo != 0.0f)
            {
                glm::vec3 p(global[i][3]);
                global[i] = Matrix_Translate(p.x, p.y, p.z)
                          * Matrix_Rotate(a.angulo, glm::vec4(a.eixo, 0.0f))
                          * Matrix_Translate(-p.x, -p.y, -p.z)
                          * global[i];
            }
    }
}

glm::mat4 Esqueleto_MatrizOsso(const PoseEsqueleto& pose, const std::vector<AjusteOsso>& ajustes, int osso)
{
    if (osso < 0 || osso >= (int)g_Ossos.size() || pose.t.size() != g_Ossos.size())
        return glm::mat4(1.0f);
    std::vector<glm::mat4> global;
    CalcularGlobais(pose, ajustes, global);
    return global[osso];
}

void Esqueleto_Desenhar(const glm::mat4& model, const PoseEsqueleto& pose,
                        const std::vector<AjusteOsso>& ajustes, bool olhos)
{
    size_t n = g_Ossos.size();
    if (n == 0 || pose.t.size() != n)
        return;

    std::vector<glm::mat4> global;
    CalcularGlobais(pose, ajustes, global);

    // Matriz de cada osso para o vertex shader: leva o vértice da pose de
    // repouso (bind) para a pose atual
    static glm::mat4 ossos[MAX_OSSOS];
    for (size_t i = 0; i < n && i < (size_t)MAX_OSSOS; ++i)
        ossos[i] = global[i] * g_Ossos[i].inversa_bind;

    // Locais dos uniforms (o programa pode ser recarregado)
    static GLint programa = -1, loc_ossos = -1, loc_skinning = -1;
    GLint atual = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &atual);
    if (atual != programa)
    {
        programa     = atual;
        loc_ossos    = glGetUniformLocation(programa, "bones");
        loc_skinning = glGetUniformLocation(programa, "skinned");
    }

    glUniformMatrix4fv(loc_ossos, (GLsizei)std::min(n, (size_t)MAX_OSSOS), GL_FALSE, glm::value_ptr(ossos[0]));
    glUniform1i(loc_skinning, 1);
    glUniformMatrix4fv(g_model_uniform, 1, GL_FALSE, glm::value_ptr(model));
    glUniform3f(g_object_scale_uniform, 1.0f, 1.0f, 1.0f);

    for (const MalhaSkin& m : g_Malhas)
    {
        if (m.material == MAT_OLHO && !olhos)
            continue;
        // O vestido é um tecido sem espessura: os dois lados aparecem
        bool dupla_face = (m.material == MAT_VESTIDO);
        if (dupla_face)
            glDisable(GL_CULL_FACE);
        glUniform1i(g_object_id_uniform, m.material);
        glBindVertexArray(m.vao);
        glDrawElements(GL_TRIANGLES, m.num_indices, GL_UNSIGNED_INT, 0);
        if (dupla_face)
            glEnable(GL_CULL_FACE);
    }
    glBindVertexArray(0);
    glUniform1i(loc_skinning, 0);
}
