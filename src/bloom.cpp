// Bloom (pós-processamento). Veja bloom.h.

#include <cstdio>
#include <algorithm>

#include "bloom.h"

// Definidas em main.cpp
GLuint LoadShader_Vertex(const char* filename);
GLuint LoadShader_Fragment(const char* filename);
GLuint CreateGpuProgram(GLuint vertex_shader_id, GLuint fragment_shader_id);
extern GLuint g_GpuProgramID;

bool g_BloomLigado = true;

// Unidades de textura usadas só durante o bloom (o shader principal usa as
// unidades 0 a 11 e o texto, a 31)
static const int UNIDADE_IMAGEM = 12;
static const int UNIDADE_BRILHO = 13;

static const float LIMIAR      = 1.05f; // brilho (depois da correção gamma) a partir do qual "vaza"
static const float INTENSIDADE = 0.85f;
static const int   PASSADAS    = 2;     // quantas vezes o desfoque (horizontal + vertical) é aplicado

// Cor em ponto flutuante de 32 bits por pixel (11 + 11 + 10 bits, sem
// alfa): guarda valores acima de 1, com metade da memória do RGBA16F, o que
// deixa o MSAA bem mais leve
static const GLenum FORMATO = GL_R11F_G11F_B10F;

static int    g_Largura = 0, g_Altura = 0;
static GLuint g_FboMsaa = 0, g_CorMsaa = 0, g_ProfMsaa = 0; // onde a cena é desenhada
static GLuint g_FboCena = 0, g_TexCena = 0;                 // cena resolvida (sem MSAA)
static GLuint g_FboBrilho[2] = { 0, 0 }, g_TexBrilho[2] = { 0, 0 }; // meia resolução, "ping-pong"
static GLuint g_Vao = 0;
static GLuint g_Programa = 0;
static GLint  g_u_modo = -1, g_u_passo = -1, g_u_limiar = -1, g_u_intensidade = -1;
static bool   g_Desenhando = false; // a cena atual está no framebuffer do bloom
static bool   g_Censura = false;    // mosaico por cima da personagem (banho, vaso)
static float  g_CensuraX = 0.0f, g_CensuraY = 0.0f, g_CensuraRaio = 0.0f; // pixels
static GLint  g_u_censura = -1, g_u_censura_regiao = -1, g_u_tela = -1;

static GLuint CriarTextura(int w, int h)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, FORMATO, w, h, 0, GL_RGB, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

static GLuint FboComTextura(GLuint tex)
{
    GLuint f;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    return f;
}

static void Liberar()
{
    glDeleteFramebuffers(1, &g_FboMsaa);
    glDeleteRenderbuffers(1, &g_CorMsaa);
    glDeleteRenderbuffers(1, &g_ProfMsaa);
    glDeleteFramebuffers(1, &g_FboCena);
    glDeleteTextures(1, &g_TexCena);
    glDeleteFramebuffers(2, g_FboBrilho);
    glDeleteTextures(2, g_TexBrilho);
}

void Bloom_Redimensionar(int largura, int altura)
{
    if (largura <= 0 || altura <= 0 || (largura == g_Largura && altura == g_Altura))
        return; // janela minimizada ou mesmo tamanho
    if (g_Largura > 0)
        Liberar();
    g_Largura = largura;
    g_Altura  = altura;

    GLint amostras = 4, maximo = 4;
    glGetIntegerv(GL_MAX_SAMPLES, &maximo);
    amostras = std::min(amostras, (int)maximo);

    // Cena: cor em ponto flutuante + profundidade, com MSAA
    glGenFramebuffers(1, &g_FboMsaa);
    glBindFramebuffer(GL_FRAMEBUFFER, g_FboMsaa);
    glGenRenderbuffers(1, &g_CorMsaa);
    glBindRenderbuffer(GL_RENDERBUFFER, g_CorMsaa);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, amostras, FORMATO, largura, altura);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g_CorMsaa);
    glGenRenderbuffers(1, &g_ProfMsaa);
    glBindRenderbuffer(GL_RENDERBUFFER, g_ProfMsaa);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, amostras, GL_DEPTH_COMPONENT24, largura, altura);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_ProfMsaa);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

    g_TexCena = CriarTextura(largura, altura);
    g_FboCena = FboComTextura(g_TexCena);
    for (int i = 0; i < 2; ++i)
    {
        g_TexBrilho[i] = CriarTextura(std::max(1, largura / 2), std::max(1, altura / 2));
        g_FboBrilho[i] = FboComTextura(g_TexBrilho[i]);
        ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    if (!ok)
    {
        fprintf(stderr, "AVISO: framebuffer do bloom incompleto; bloom desligado.\n");
        g_BloomLigado = false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Bloom_CarregarShaders()
{
    GLuint vs = LoadShader_Vertex("../../src/shader_tela_vertex.glsl");
    GLuint fs = LoadShader_Fragment("../../src/shader_bloom_fragment.glsl");
    if (g_Programa != 0)
        glDeleteProgram(g_Programa);
    g_Programa = CreateGpuProgram(vs, fs);
    g_u_modo        = glGetUniformLocation(g_Programa, "modo");
    g_u_passo       = glGetUniformLocation(g_Programa, "passo");
    g_u_limiar      = glGetUniformLocation(g_Programa, "limiar");
    g_u_intensidade = glGetUniformLocation(g_Programa, "intensidade");
    g_u_censura        = glGetUniformLocation(g_Programa, "censura");
    g_u_censura_regiao = glGetUniformLocation(g_Programa, "censura_regiao");
    g_u_tela           = glGetUniformLocation(g_Programa, "tela");
    glUseProgram(g_Programa);
    glUniform1i(glGetUniformLocation(g_Programa, "imagem"), UNIDADE_IMAGEM);
    glUniform1i(glGetUniformLocation(g_Programa, "brilho"), UNIDADE_BRILHO);
    glUseProgram(0);
}

void Bloom_Inicializar(int largura, int altura)
{
    // O triângulo que cobre a tela é gerado no vertex shader (gl_VertexID);
    // o perfil core só exige que algum VAO esteja ligado
    glGenVertexArrays(1, &g_Vao);
    Bloom_CarregarShaders();
    Bloom_Redimensionar(largura, altura);
}

GLuint Bloom_FramebufferCena()
{
    return g_Desenhando ? g_FboMsaa : 0;
}

void Bloom_Censurar(bool ativa)
{
    g_Censura = ativa;
}

void Bloom_RegiaoCensura(float centro_x, float centro_y, float raio)
{
    g_CensuraX = centro_x;
    g_CensuraY = centro_y;
    g_CensuraRaio = raio;
}

void Bloom_ComecarCena()
{
    // A censura também precisa da cena numa textura, mesmo sem bloom
    g_Desenhando = (g_BloomLigado || g_Censura) && g_FboMsaa != 0;
    glBindFramebuffer(GL_FRAMEBUFFER, Bloom_FramebufferCena());
    glViewport(0, 0, g_Largura, g_Altura);
}

// Desenha o triângulo da tela com o programa do bloom no "modo" dado
static void Passo(int modo, GLuint fbo, int w, int h, GLuint imagem, GLuint brilho, float px, float py)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, w, h);
    glActiveTexture(GL_TEXTURE0 + UNIDADE_IMAGEM);
    glBindTexture(GL_TEXTURE_2D, imagem);
    glActiveTexture(GL_TEXTURE0 + UNIDADE_BRILHO);
    glBindTexture(GL_TEXTURE_2D, brilho);
    glUniform1i(g_u_modo, modo);
    glUniform2f(g_u_passo, px, py);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void Bloom_TerminarCena()
{
    if (!g_Desenhando)
        return;
    g_Desenhando = false;

    // 1. Resolve o MSAA (média das amostras de cada pixel)
    glBindFramebuffer(GL_READ_FRAMEBUFFER, g_FboMsaa);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_FboCena);
    glBlitFramebuffer(0, 0, g_Largura, g_Altura, 0, 0, g_Largura, g_Altura, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glUseProgram(g_Programa);
    glBindVertexArray(g_Vao);
    glUniform1f(g_u_limiar, LIMIAR);
    glUniform1f(g_u_intensidade, g_BloomLigado ? INTENSIDADE : 0.0f);
    glUniform2f(g_u_tela, (float)g_Largura, (float)g_Altura);
    glUniform1i(g_u_censura, g_Censura ? 1 : 0);
    // Blocos do mosaico: ~1/3.5 do raio, bem "quadriculado" como no jogo
    glUniform4f(g_u_censura_regiao, g_CensuraX, g_CensuraY, g_CensuraRaio, std::max(9.0f, g_CensuraRaio / 3.5f));

    int w = std::max(1, g_Largura / 2), h = std::max(1, g_Altura / 2);

    if (g_BloomLigado)
    {
        // 2. Só o que é mais claro que o limiar, em meia resolução
        Passo(0, g_FboBrilho[0], w, h, g_TexCena, 0, 0.0f, 0.0f);

        // 3. Desfoque gaussiano separável: horizontal (0 -> 1) e vertical (1 -> 0)
        for (int i = 0; i < PASSADAS; ++i)
        {
            Passo(1, g_FboBrilho[1], w, h, g_TexBrilho[0], 0, 1.0f / w, 0.0f);
            Passo(1, g_FboBrilho[0], w, h, g_TexBrilho[1], 0, 0.0f, 1.0f / h);
        }
    }

    // 4. Cena + brilho (e o mosaico da censura), na tela
    Passo(2, 0, g_Largura, g_Altura, g_TexCena, g_TexBrilho[0], 0.0f, 0.0f);

    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_DEPTH_TEST);
    glClear(GL_DEPTH_BUFFER_BIT); // a interface começa com a profundidade limpa
    glUseProgram(g_GpuProgramID);
}
