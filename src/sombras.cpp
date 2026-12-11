// Sombras com shadow mapping. Veja sombras.h.

#include <cmath>
#include <cstdio>
#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "sombras.h"
#include "matrices.h"

extern GLint g_view_uniform;
extern GLint g_projection_uniform;

bool g_SombrasLigadas = true;

// Resolução do mapa (texels de cada lado). Com o quadrado de ~40 m da
// câmera da casa, cada texel cobre 2 cm. (4096 deixa a sombra um pouco mais
// nítida, mas custa ~25% dos quadros por segundo numa GPU integrada.)
static const int TAMANHO_MAPA = 2048;

// Distância do "olho" do sol até o centro, e profundidade da caixa
// ortográfica. O olho fica longe para pegar árvores e casas que estão entre
// o centro e o sol, mesmo com o sol baixo.
static const float DISTANCIA_SOL = 100.0f;
static const float PROFUNDIDADE  = 200.0f;

static GLuint g_Framebuffer = 0;
static GLuint g_Textura     = 0;
static int    g_Tamanho     = TAMANHO_MAPA;
static GLint  g_FramebufferAnterior = 0; // onde a cena estava sendo desenhada (tela ou bloom)

static glm::mat4 g_View(1.0f), g_Projection(1.0f);
static float     g_TexelMetros = 0.01f; // lado de um texel no mundo

static GLint g_uniform_passo  = -1; // passo_sombra
static GLint g_uniform_ativa  = -1; // sombra_ativa
static GLint g_uniform_matriz = -1; // matriz_sombra
static GLint g_uniform_texel  = -1; // texel_sombra

void Sombras_Inicializar(GLuint unidade)
{
    GLint maximo = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximo);
    g_Tamanho = std::min(TAMANHO_MAPA, (int)maximo);

    // Textura de profundidade. Com GL_TEXTURE_COMPARE_MODE, uma leitura com
    // sampler2DShadow já devolve o resultado da comparação (0 = na sombra,
    // 1 = iluminado), e com GL_LINEAR a GPU ainda mistura as comparações dos
    // 4 texels vizinhos (bordas mais suaves).
    glGenTextures(1, &g_Textura);
    glActiveTexture(GL_TEXTURE0 + unidade);
    glBindTexture(GL_TEXTURE_2D, g_Textura);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, g_Tamanho, g_Tamanho, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // Fora do mapa = profundidade máxima = nada faz sombra
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float borda[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borda);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindSampler(unidade, 0); // usa os parâmetros acima (e não um sampler object)

    // Framebuffer só com profundidade (nenhuma cor é escrita)
    glGenFramebuffers(1, &g_Framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, g_Framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_Textura, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        fprintf(stderr, "AVISO: framebuffer do mapa de sombra incompleto; sombras desligadas.\n");
        g_SombrasLigadas = false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Sombras_BuscarUniforms(GLuint programa)
{
    g_uniform_passo  = glGetUniformLocation(programa, "passo_sombra");
    g_uniform_ativa  = glGetUniformLocation(programa, "sombra_ativa");
    g_uniform_matriz = glGetUniformLocation(programa, "matriz_sombra");
    g_uniform_texel  = glGetUniformLocation(programa, "texel_sombra");
}

void Sombras_Preparar(glm::vec3 centro, float raio, glm::vec3 direcao_luz)
{
    glm::vec3 d = glm::normalize(direcao_luz);

    // Câmera do sol: olha para o centro, vindo da direção do sol
    glm::vec3 olho = centro + d * DISTANCIA_SOL;
    glm::vec4 cima = (std::fabs(d.y) > 0.99f) ? glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)
                                              : glm::vec4(0.0f, 1.0f, 0.0f, 0.0f);
    g_View = Matrix_Camera_View(glm::vec4(olho, 1.0f), glm::vec4(-d, 0.0f), cima);

    // Projeção ortográfica: os raios do sol são paralelos
    g_Projection = Matrix_Orthographic(-raio, raio, -raio, raio, -1.0f, -PROFUNDIDADE);
    g_TexelMetros = 2.0f * raio / g_Tamanho;

    // Quando a câmera anda, o quadrado do mapa anda junto. Se ele andar uma
    // fração de texel, as bordas das sombras "tremem". Por isso arredondamos
    // o deslocamento para um número inteiro de texels.
    glm::vec4 origem = g_Projection * g_View * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    float meio = 0.5f * g_Tamanho;
    glm::vec2 texels(origem.x * meio, origem.y * meio);
    glm::vec2 ajuste = (glm::round(texels) - texels) / meio;
    g_Projection[3][0] += ajuste.x;
    g_Projection[3][1] += ajuste.y;
}

glm::mat4 Sombras_Matriz()
{
    return g_Projection * g_View;
}

void Sombras_ComecarPasso()
{
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &g_FramebufferAnterior);
    glBindFramebuffer(GL_FRAMEBUFFER, g_Framebuffer);
    glViewport(0, 0, g_Tamanho, g_Tamanho);
    glClear(GL_DEPTH_BUFFER_BIT);

    // Empurra a profundidade gravada um pouco para longe do sol (mais nas
    // superfícies inclinadas em relação a ele). Sem isso, uma superfície
    // faz sombra nela mesma ("shadow acne": listras escuras).
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);

    glUniformMatrix4fv(g_view_uniform,       1, GL_FALSE, glm::value_ptr(g_View));
    glUniformMatrix4fv(g_projection_uniform, 1, GL_FALSE, glm::value_ptr(g_Projection));
    glUniform1i(g_uniform_passo, 1);
    glUniform1i(g_uniform_ativa, 0);
}

void Sombras_TerminarPasso(int largura, int altura)
{
    glDisable(GL_POLYGON_OFFSET_FILL);
    glUniform1i(g_uniform_passo, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_FramebufferAnterior);
    glViewport(0, 0, largura, altura);
}

void Sombras_Usar(bool ativa)
{
    glUniform1i(g_uniform_passo, 0);
    glUniform1i(g_uniform_ativa, (ativa && g_SombrasLigadas) ? 1 : 0);
    glm::mat4 m = Sombras_Matriz();
    glUniformMatrix4fv(g_uniform_matriz, 1, GL_FALSE, glm::value_ptr(m));
    glUniform1f(g_uniform_texel, g_TexelMetros);
}
