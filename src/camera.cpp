// Câmeras do jogo: câmera da casa (estilo The Sims), câmera do personagem e
// câmera livre, com transições em curva de Bézier cúbica. Veja camera.h.

#include <cmath>
#include <algorithm>
#include <glm/glm.hpp>

#include "camera.h"
#include "matrices.h"
#include "cena.h" // inclui glad, que precisa vir antes do GLFW

#include <GLFW/glfw3.h>

TipoCamera g_TipoCamera = CAMERA_CASA;

static const float PI = 3.14159265f;

// --- Câmera da casa (look-at em órbita de um ponto do chão) ------------------
// Valores "desejados" (alterados pelo mouse/teclado) e valores "atuais", que
// se aproximam dos desejados a cada quadro (movimento suave baseado em dt).
struct Orbita
{
    glm::vec3 alvo;  // ponto do chão para onde a câmera olha
    float     theta; // ângulo em volta do eixo Y
    float     phi;   // inclinação: ~0 = de lado, ~pi/2 = de cima
    float     dist;  // distância até o alvo
};
static Orbita g_CasaDesejada;
static Orbita g_CasaAtual;
static Orbita g_CasaAntesDecoracao; // para voltar ao sair do modo decoração

static const float CASA_PHI_MIN  = 0.12f;             // quase de lado
static const float CASA_PHI_MAX  = PI / 2.0f - 0.02f; // quase de cima
static const float CASA_DIST_MIN = 3.0f;
static const float CASA_DIST_MAX = 35.0f;

// --- Câmera livre --------------------------------------------------------------
static glm::vec3 g_LivrePosicao;
static float     g_LivreTheta;
static float     g_LivrePhi;

// --- Câmera do personagem (look-at em órbita do personagem) -------------------
static glm::vec3 g_AlvoSuave;  // segue o personagem com atraso (suavização)
static float     g_SegueTheta = 0.6f;
static float     g_SeguePhi   = 0.95f;
static float     g_SegueDist  = 5.0f;

// --- Transição em curva de Bézier ----------------------------------------------
struct Transicao
{
    bool      ativa;
    float     t;        // 0 -> 1
    float     duracao;  // segundos
    glm::vec3 P0, P1, P2, P3;
    glm::vec3 alvo_inicial; // para onde a câmera antiga olhava
};
static Transicao g_Transicao = { false, 0.0f, 1.2f };

static TipoCamera g_CameraAntesDecoracao = CAMERA_CASA;

static glm::vec3 DirecaoEsferica(float theta, float phi)
{
    return glm::vec3(std::cos(phi) * std::sin(theta),
                     std::sin(phi),
                     std::cos(phi) * std::cos(theta));
}

// Posição e ponto observado de cada câmera (sem considerar transição)
static glm::vec3 PosicaoDe(TipoCamera tipo)
{
    if (tipo == CAMERA_CASA)
        return g_CasaAtual.alvo + g_CasaAtual.dist * DirecaoEsferica(g_CasaAtual.theta, g_CasaAtual.phi);

    if (tipo == CAMERA_LIVRE)
        return g_LivrePosicao;

    // Personagem: se houver uma parede entre o personagem e a câmera,
    // aproximamos a câmera para ficar na frente dela (teste raio x caixa).
    glm::vec3 dir = DirecaoEsferica(g_SegueTheta, g_SeguePhi);
    Raio r = { g_AlvoSuave, dir };
    float dist = Cena_DistanciaAteParede(r, g_SegueDist) - 0.2f;
    dist = std::max(0.3f, dist);
    return g_AlvoSuave + dist * dir;
}

static glm::vec3 AlvoDe(TipoCamera tipo)
{
    if (tipo == CAMERA_CASA)
        return g_CasaAtual.alvo;
    if (tipo == CAMERA_LIVRE)
        return g_LivrePosicao + DirecaoEsferica(g_LivreTheta, g_LivrePhi);
    return g_AlvoSuave;
}

// Curva de Bézier cúbica: B(t) = (1-t)^3 P0 + 3(1-t)^2 t P1 + 3(1-t) t^2 P2 + t^3 P3
static glm::vec3 Bezier(const Transicao& tr, float t)
{
    float u = 1.0f - t;
    return (u * u * u) * tr.P0
         + (3.0f * u * u * t) * tr.P1
         + (3.0f * u * t * t) * tr.P2
         + (t * t * t) * tr.P3;
}

// Suaviza o início e o fim da transição (acelera e desacelera)
static float Suavizar(float t)
{
    return t * t * (3.0f - 2.0f * t);
}

static float FracaoTransicao()
{
    return Suavizar(std::min(1.0f, g_Transicao.t));
}

void Camera_Inicializar()
{
    g_CasaDesejada.alvo  = glm::vec3(0.0f);
    g_CasaDesejada.theta = 0.6f;
    g_CasaDesejada.phi   = 0.8f;
    g_CasaDesejada.dist  = 16.0f;
    g_CasaAtual = g_CasaDesejada;

    g_LivrePosicao = glm::vec3(7.0f, 10.0f, 11.0f);
    glm::vec3 d = glm::normalize(glm::vec3(0.0f) - g_LivrePosicao);
    g_LivreTheta = std::atan2(d.x, d.z);
    g_LivrePhi   = std::asin(d.y);

    g_AlvoSuave = glm::vec3(0.0f);
}

// Inicia uma transição em curva de Bézier da câmera atual para "nova"
static void IniciarTransicao(TipoCamera nova)
{
    // P0 e o ponto observado são os da câmera como ela está agora (que pode
    // estar no meio de outra transição)
    glm::vec3 p0   = glm::vec3(Camera_Posicao());
    glm::vec3 alvo = g_Transicao.ativa
                   ? glm::mix(g_Transicao.alvo_inicial, AlvoDe(g_TipoCamera), FracaoTransicao())
                   : AlvoDe(g_TipoCamera);

    g_TipoCamera = nova;
    if (nova == CAMERA_CASA)
        g_CasaAtual = g_CasaDesejada; // P3 exato, sem a suavização

    glm::vec3 p3 = PosicaoDe(nova);

    // P1 e P2: pontos a 1/3 e 2/3 do caminho, elevados e afastados do centro
    // da cena, para a câmera descrever um arco por cima em vez de atravessar
    // paredes em linha reta.
    float distancia = glm::length(p3 - p0);
    float elevacao  = 2.0f + 0.5f * distancia;
    glm::vec3 meio  = (p0 + p3) * 0.5f;
    glm::vec3 afastar(meio.x, 0.0f, meio.z);
    afastar = (glm::length(afastar) > 0.01f) ? glm::normalize(afastar) * (0.3f * distancia) : glm::vec3(0.0f);

    g_Transicao.ativa   = true;
    g_Transicao.t       = 0.0f;
    g_Transicao.duracao = 1.2f;
    g_Transicao.P0 = p0;
    g_Transicao.P1 = p0 + (p3 - p0) / 3.0f        + glm::vec3(0.0f, elevacao, 0.0f) + afastar;
    g_Transicao.P2 = p0 + (p3 - p0) * (2.0f / 3.0f) + glm::vec3(0.0f, elevacao, 0.0f) + afastar;
    g_Transicao.P3 = p3;
    g_Transicao.alvo_inicial = alvo;
}

void Camera_Definir(TipoCamera nova)
{
    if (nova == g_TipoCamera && !g_Transicao.ativa)
        return;
    IniciarTransicao(nova);
}

void Camera_Alternar()
{
    // Ordem: casa -> personagem -> livre -> casa
    if      (g_TipoCamera == CAMERA_CASA)       Camera_Definir(CAMERA_PERSONAGEM);
    else if (g_TipoCamera == CAMERA_PERSONAGEM) Camera_Definir(CAMERA_LIVRE);
    else                                        Camera_Definir(CAMERA_CASA);
}

void Camera_VistaDeCima(bool ativar)
{
    if (ativar)
    {
        g_CameraAntesDecoracao = g_TipoCamera;
        g_CasaAntesDecoracao   = g_CasaDesejada;

        // Vista de cima da casa inteira, como na Imagem 3 do SPEC
        g_CasaDesejada.alvo = glm::vec3(0.0f);
        g_CasaDesejada.phi  = 1.05f;
        g_CasaDesejada.dist = 17.0f;
        IniciarTransicao(CAMERA_CASA);
    }
    else
    {
        g_CasaDesejada = g_CasaAntesDecoracao;
        IniciarTransicao(g_CameraAntesDecoracao);
    }
}

void Camera_Atualizar(GLFWwindow* window, float dt, glm::vec3 posicao_personagem)
{
    // Alvo da câmera do personagem: aproxima-se do personagem a cada quadro
    // (interpolação exponencial baseada em dt -> movimento suave).
    glm::vec3 alvo = posicao_personagem + glm::vec3(0.0f, 1.0f, 0.0f);
    g_AlvoSuave += (alvo - g_AlvoSuave) * std::min(1.0f, 6.0f * dt);

    // Avança a transição de câmera
    if (g_Transicao.ativa)
    {
        g_Transicao.t += dt / g_Transicao.duracao;
        if (g_Transicao.t >= 1.0f)
            g_Transicao.ativa = false;
    }

    auto tecla = [&](int k) { return glfwGetKey(window, k) == GLFW_PRESS; };
    float rapido = tecla(GLFW_KEY_LEFT_SHIFT) ? 2.5f : 1.0f;

    // Suavização da câmera da casa: os valores atuais se aproximam dos desejados
    float k = std::min(1.0f, 10.0f * dt);
    g_CasaAtual.alvo  += (g_CasaDesejada.alvo  - g_CasaAtual.alvo)  * k;
    g_CasaAtual.theta += (g_CasaDesejada.theta - g_CasaAtual.theta) * k;
    g_CasaAtual.phi   += (g_CasaDesejada.phi   - g_CasaAtual.phi)   * k;
    g_CasaAtual.dist  += (g_CasaDesejada.dist  - g_CasaAtual.dist)  * k;

    if (g_TipoCamera == CAMERA_CASA)
    {
        // WASD arrasta o ponto de foco pelo chão, relativo à direção da câmera.
        // A velocidade cresce com o zoom (de longe anda mais rápido).
        glm::vec3 frente = -DirecaoEsferica(g_CasaDesejada.theta, 0.0f); // horizontal
        glm::vec3 direita(-frente.z, 0.0f, frente.x);

        glm::vec3 mov(0.0f);
        if (tecla(GLFW_KEY_W)) mov += frente;
        if (tecla(GLFW_KEY_S)) mov -= frente;
        if (tecla(GLFW_KEY_D)) mov += direita;
        if (tecla(GLFW_KEY_A)) mov -= direita;
        if (glm::length(mov) > 0.0f)
        {
            float vel = 0.8f * g_CasaDesejada.dist * rapido;
            g_CasaDesejada.alvo += glm::normalize(mov) * vel * dt;
            g_CasaDesejada.alvo.x = std::max(-20.0f, std::min(20.0f, g_CasaDesejada.alvo.x));
            g_CasaDesejada.alvo.z = std::max(-20.0f, std::min(20.0f, g_CasaDesejada.alvo.z));
        }
    }
    else if (g_TipoCamera == CAMERA_LIVRE)
    {
        glm::vec3 frente  = DirecaoEsferica(g_LivreTheta, g_LivrePhi);
        glm::vec3 direita = glm::normalize(glm::cross(frente, glm::vec3(0.0f, 1.0f, 0.0f)));

        glm::vec3 mov(0.0f);
        if (tecla(GLFW_KEY_W))            mov += frente;
        if (tecla(GLFW_KEY_S))            mov -= frente;
        if (tecla(GLFW_KEY_D))            mov += direita;
        if (tecla(GLFW_KEY_A))            mov -= direita;
        if (tecla(GLFW_KEY_SPACE))        mov.y += 1.0f;
        if (tecla(GLFW_KEY_LEFT_CONTROL)) mov.y -= 1.0f;

        if (glm::length(mov) > 0.0f)
            g_LivrePosicao += glm::normalize(mov) * 5.0f * rapido * dt;
    }
}

void Camera_Girar(float dx, float dy)
{
    if (g_TipoCamera == CAMERA_CASA)
    {
        // Arrastar para os lados gira em volta da casa; para cima/baixo inclina
        // entre a vista de lado e a vista de cima.
        g_CasaDesejada.theta -= 0.006f * dx;
        g_CasaDesejada.phi   += 0.006f * dy;
        g_CasaDesejada.phi = std::max(CASA_PHI_MIN, std::min(CASA_PHI_MAX, g_CasaDesejada.phi));
    }
    else if (g_TipoCamera == CAMERA_LIVRE)
    {
        g_LivreTheta -= 0.004f * dx;
        g_LivrePhi   -= 0.004f * dy;
        g_LivrePhi = std::max(-PI / 2 + 0.05f, std::min(PI / 2 - 0.05f, g_LivrePhi));
    }
    else
    {
        g_SegueTheta -= 0.008f * dx;
        g_SeguePhi   += 0.008f * dy;
        g_SeguePhi = std::max(0.05f, std::min(PI / 2 - 0.05f, g_SeguePhi));
    }
}

void Camera_Rodinha(float delta)
{
    if (g_TipoCamera == CAMERA_CASA)
    {
        // Zoom proporcional: cada "clique" da rodinha muda 12% da distância
        g_CasaDesejada.dist *= std::pow(0.88f, delta);
        g_CasaDesejada.dist = std::max(CASA_DIST_MIN, std::min(CASA_DIST_MAX, g_CasaDesejada.dist));
    }
    else if (g_TipoCamera == CAMERA_LIVRE)
        g_LivrePosicao += DirecaoEsferica(g_LivreTheta, g_LivrePhi) * delta;
    else
        g_SegueDist = std::max(1.5f, std::min(20.0f, g_SegueDist - 0.5f * delta));
}

glm::vec4 Camera_Posicao()
{
    if (g_Transicao.ativa)
        return glm::vec4(Bezier(g_Transicao, FracaoTransicao()), 1.0f);
    return glm::vec4(PosicaoDe(g_TipoCamera), 1.0f);
}

glm::mat4 Camera_MatrizView()
{
    glm::vec4 c  = Camera_Posicao();
    glm::vec4 up = glm::vec4(0.0f, 1.0f, 0.0f, 0.0f);

    // Durante a transição o ponto observado vai do alvo da câmera antiga ao
    // da nova; fora dela, cada câmera olha para o seu próprio alvo.
    glm::vec3 alvo = AlvoDe(g_TipoCamera);
    if (g_Transicao.ativa)
        alvo = glm::mix(g_Transicao.alvo_inicial, alvo, FracaoTransicao());

    glm::vec4 v = glm::vec4(alvo, 1.0f) - c;
    if (glm::length(glm::vec3(v)) < 1e-4f)
        v = glm::vec4(0.0f, 0.0f, -1.0f, 0.0f);
    return Matrix_Camera_View(c, v, up);
}

glm::vec3 Camera_FrenteHorizontal()
{
    glm::vec3 f = AlvoDe(g_TipoCamera) - glm::vec3(Camera_Posicao());
    f.y = 0.0f;
    if (glm::length(f) < 1e-4f)
        return glm::vec3(0.0f, 0.0f, -1.0f);
    return glm::normalize(f);
}
