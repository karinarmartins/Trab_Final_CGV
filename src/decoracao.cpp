// Modo decoração: selecionar, mover, girar, criar e remover móveis com o mouse.

#include "decoracao.h"
#include "cena.h" // inclui glad, que precisa vir antes do GLFW
#include "personagem.h"
#include "loja.h"
#include "missoes.h"
#include "ui.h"

#include <GLFW/glfw3.h>
#include <cmath>
#include <vector>
#include "matrices.h"

bool g_ModoDecoracao = false;

static const float PI = 3.14159265f;

static int       g_Carregando = -1;   // índice do móvel na mão, ou -1
static bool      g_EhNovo     = false; // móvel recém-criado (Esc remove)
static glm::vec3 g_PosOriginal;
static float     g_RotOriginal;

// Enfeites (estátua, vaso) que estavam em cima do móvel pego: vão junto com
// ele. Guardamos a posição e a rotação de cada um no sistema do móvel.
struct EnfeiteCarregado { int indice; glm::vec3 local; float rot_local; };
static std::vector<EnfeiteCarregado> g_EnfeitesJuntos;

static void PegarEnfeitesEmCima(int i)
{
    g_EnfeitesJuntos.clear();
    const Movel& m = g_Moveis[i];
    if (Cena_EhEnfeite(m.tipo))
        return;
    AABB c = Cena_AABBDoMovel(m);
    glm::mat4 inv = Matrix_Rotate_Y(-m.rotacao_y) * Matrix_Translate(-m.posicao.x, -m.posicao.y, -m.posicao.z);
    for (size_t k = 0; k < g_Moveis.size(); ++k)
    {
        const Movel& e = g_Moveis[k];
        if (!Cena_EhEnfeite(e.tipo) || !Intersecao_PontoXZ_AABB(e.posicao.x, e.posicao.z, c) ||
            std::fabs(e.posicao.y - c.max.y) > 0.05f)
            continue;
        glm::vec3 local = glm::vec3(inv * glm::vec4(e.posicao, 1.0f));
        g_EnfeitesJuntos.push_back({ (int)k, local, e.rotacao_y - m.rotacao_y });
    }
}

// Reposiciona os enfeites que vão junto com o móvel na mão
static void MoverEnfeitesJuntos()
{
    if (g_Carregando < 0)
        return;
    const Movel& m = g_Moveis[g_Carregando];
    glm::mat4 M = Matrix_Translate(m.posicao.x, m.posicao.y, m.posicao.z) * Matrix_Rotate_Y(m.rotacao_y);
    for (const EnfeiteCarregado& e : g_EnfeitesJuntos)
    {
        g_Moveis[e.indice].posicao   = glm::vec3(M * glm::vec4(e.local, 1.0f));
        g_Moveis[e.indice].rotacao_y = m.rotacao_y + e.rot_local;
    }
}

bool Decoracao_Carregando()
{
    return g_Carregando >= 0;
}

// Posição válida = sem colidir com paredes/móveis e sem cair em cima do personagem
static bool PosicaoValida(int i)
{
    if (!Cena_PosicaoValida(i))
        return false;
    if (Cena_EhEnfeite(g_Moveis[i].tipo))
        return true;
    glm::vec3 centro = g_Personagem.posicao + glm::vec3(0.0f, 0.5f, 0.0f);
    return !Intersecao_Esfera_AABB(centro, 0.3f, Cena_AABBDoMovel(g_Moveis[i]));
}

static void Soltar();

// O móvel na mão é soltado: se for novo, é pago agora
static void Confirmar()
{
    if (g_EhNovo)
    {
        TipoMovel tipo = g_Moveis[g_Carregando].tipo;
        int preco = Loja_Preco(tipo);
        if (!Loja_Gastar(preco))
        {
            UI_Aviso("Moedas insuficientes", false);
            return;
        }
        UI_Aviso("Comprou " + Loja_Nome(tipo) + " por " + std::to_string(preco) + " moedas", true);
        Missoes_EventoCompra(tipo);
    }
    if (Cena_MovelBloqueiaPorta(g_Carregando))
        UI_Aviso("Atencao: este movel bloqueia uma porta", false);
    Soltar();
}

static void Soltar()
{
    g_EnfeitesJuntos.clear();
    Cena_AjustarEnfeites(); // apoia os enfeites no que ficou embaixo deles
    g_Carregando     = -1;
    g_MovelDestacado = -1;
    g_DestaqueValido = true;
}

static void Cancelar()
{
    if (g_Carregando < 0)
        return;
    if (g_EhNovo)
    {
        // Ainda não pago: sai da casa. (Pode não ser o último da lista: um
        // lixo pode ter sido criado depois dele.)
        g_Moveis.erase(g_Moveis.begin() + g_Carregando);
        Personagem_MovelRemovido(g_Carregando);
    }
    else
    {
        g_Moveis[g_Carregando].posicao   = g_PosOriginal;
        g_Moveis[g_Carregando].rotacao_y = g_RotOriginal;
        MoverEnfeitesJuntos(); // voltam junto
    }
    Soltar();
}

void Decoracao_AlternarModo()
{
    Cancelar();
    g_ModoDecoracao = !g_ModoDecoracao;
}

// Ponto do chão sob o cursor (raio x plano y = 0)
static bool PontoNoChao(const Raio& raio, glm::vec3& ponto)
{
    float t;
    if (!Intersecao_Raio_PlanoY(raio, 0.0f, t))
        return false;
    ponto = raio.origem + t * raio.direcao;
    return true;
}

void Decoracao_Atualizar(const Raio& raio)
{
    if (!g_ModoDecoracao || g_Carregando < 0)
        return;

    glm::vec3 p;
    if (PontoNoChao(raio, p))
    {
        Movel& m = g_Moveis[g_Carregando];
        m.posicao = glm::vec3(p.x, 0.0f, p.z);

        // Enfeites (estátua, vaso) ficam em cima do móvel que estiver embaixo
        if (Cena_EhEnfeite(m.tipo))
            m.posicao.y = Cena_AlturaApoio(p.x, p.z, g_Carregando);
        MoverEnfeitesJuntos();
    }

    g_MovelDestacado = g_Carregando;
    g_DestaqueValido = PosicaoValida(g_Carregando);
}

void Decoracao_Clique(const Raio& raio)
{
    if (!g_ModoDecoracao)
        return;

    if (g_Carregando >= 0)
    {
        // Só solta se a posição for válida
        if (PosicaoValida(g_Carregando))
            Confirmar();
        return;
    }

    // O carro fica na rua e o lixo se recolhe no modo jogo: não são móveis
    // da decoração
    int i = Cena_MovelAtingido(raio);
    if (i >= 0 && g_Moveis[i].tipo != CARRO && g_Moveis[i].tipo != LIXO)
    {
        g_Carregando  = i;
        g_EhNovo      = false;
        g_PosOriginal = g_Moveis[i].posicao;
        g_RotOriginal = g_Moveis[i].rotacao_y;
        PegarEnfeitesEmCima(i);
        Personagem_MovelMovido(i); // se estava sendo usado, o personagem levanta
    }
}

void Decoracao_Tecla(int key, const Raio& raio)
{
    if (!g_ModoDecoracao)
        return;

    if (g_Carregando >= 0)
    {
        if (key == GLFW_KEY_Q) g_Moveis[g_Carregando].rotacao_y += PI / 2.0f;
        if (key == GLFW_KEY_E) g_Moveis[g_Carregando].rotacao_y -= PI / 2.0f;
        MoverEnfeitesJuntos();
        if (key == GLFW_KEY_ESCAPE) Cancelar();
        if (key == GLFW_KEY_DELETE || key == GLFW_KEY_BACKSPACE)
        {
            if (g_EhNovo)
            {
                Cancelar(); // ainda não foi pago: só devolve
                return;
            }
            // Vende o móvel por metade do preço
            int i = g_Carregando;
            TipoMovel tipo = g_Moveis[i].tipo;
            int valor = Loja_PrecoVenda(tipo);
            Loja_Ganhar(valor);
            UI_Aviso("Vendeu " + Loja_Nome(tipo) + ": +" + std::to_string(valor) + " moedas", true);
            g_EnfeitesJuntos.clear(); // os índices mudam; os enfeites caem no chão
            g_Moveis.erase(g_Moveis.begin() + i);
            Personagem_MovelRemovido(i);
            Soltar();
        }
        return;
    }

    // Teclas 0..9: atalhos do catálogo da loja
    if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
    {
        int tipo = Loja_ItemDaTecla(key - GLFW_KEY_0);
        if (tipo >= 0)
            Decoracao_Comprar(tipo, raio);
    }
}

void Decoracao_MovelRemovido(int indice)
{
    // Os móveis depois do removido mudaram de índice
    if (g_Carregando == indice)
        Soltar();
    else if (g_Carregando > indice)
    {
        g_Carregando -= 1;
        g_MovelDestacado = g_Carregando;
    }
    for (size_t k = 0; k < g_EnfeitesJuntos.size(); )
    {
        if (g_EnfeitesJuntos[k].indice == indice)
            g_EnfeitesJuntos.erase(g_EnfeitesJuntos.begin() + k);
        else
        {
            if (g_EnfeitesJuntos[k].indice > indice)
                g_EnfeitesJuntos[k].indice -= 1;
            ++k;
        }
    }
}

void Decoracao_Comprar(int tipo_int, const Raio& raio)
{
    TipoMovel tipo = (TipoMovel)tipo_int;
    if (!g_ModoDecoracao)
        return;
    Cancelar(); // troca o móvel novo que estava na mão (ou devolve o antigo ao lugar)

    int preco = Loja_Preco(tipo);
    if (preco > Loja_Moedas())
    {
        UI_Aviso(Loja_Nome(tipo) + " custa " + std::to_string(preco) + " moedas (voce tem " +
                 std::to_string(Loja_Moedas()) + ")", false);
        return;
    }

    glm::vec3 p(0.0f);
    PontoNoChao(raio, p);
    g_Moveis.push_back({ tipo, glm::vec3(p.x, 0.0f, p.z), 0.0f });
    g_Carregando = (int)g_Moveis.size() - 1;
    g_EhNovo     = true;
    Decoracao_Atualizar(raio);
}
