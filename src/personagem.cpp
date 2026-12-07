// Personagem: movimento (baseado em delta t), colisão, ações com animação e
// modelo hierárquico.

#include <cmath>
#include <algorithm>
#include <queue>
#include <utility>
#include <functional>
#include <glm/glm.hpp>

#include "personagem.h"
#include "necessidades.h"
#include "matrices.h"
#include "corrida.h"

Personagem g_Personagem;

// Rota até o destino: pontos intermediários (calculados pelo A*) + o destino final.
static std::vector<glm::vec3> g_Rota;

// Contorno de obstáculos: lado escolhido (+1/-1) enquanto o caminho direto
// estiver bloqueado, e por quanto tempo já está contornando.
static float g_LadoDesvio  = 0.0f;
static float g_TempoDesvio = 0.0f;

static const float VELOCIDADE      = 1.6f;  // metros por segundo
static const float VELOCIDADE_GIRO = 10.0f; // quão rápido vira para a direção do movimento
static const float RAIO_COLISAO    = 0.25f; // esfera usada no teste de colisão
static const float ALTURA_COLISAO  = 0.5f;  // altura do centro dessa esfera
static const float PI              = 3.14159265f;

// --- Tabela das ações ------------------------------------------------------------

enum TipoPose { POSE_EM_PE, POSE_SENTADO, POSE_DEITADO };

struct DadosAcao
{
    const char* atividade;   // texto mostrado na tela
    TipoPose    pose;
    float       duracao;     // segundos (no máximo)
    int         necessidade; // que necessidade sobe (-1 = nenhuma)
    float       ganho;       // quanto sobe por segundo
};

static DadosAcao Dados(Acao a)
{
    switch (a)
    {
        case ACAO_COMER:       return { "Comendo",             POSE_EM_PE,    7.0f, FOME,     0.10f };
        case ACAO_DORMIR:      return { "Dormindo",            POSE_DEITADO, 20.0f, ENERGIA,  0.06f };
        case ACAO_USAR_VASO:   return { "Usando o banheiro",   POSE_SENTADO,  6.0f, BEXIGA,   0.20f };
        case ACAO_LAVAR_MAOS:  return { "Lavando as maos",     POSE_EM_PE,    5.0f, HIGIENE,  0.12f };
        case ACAO_SENTAR:      return { "Descansando",         POSE_SENTADO, 10.0f, CONFORTO, 0.08f };
        case ACAO_ASSISTIR_TV: return { "Assistindo TV",       POSE_SENTADO, 15.0f, DIVERSAO, 0.06f };
        case ACAO_LIGAR_TV:    return { "Mexendo na TV",       POSE_EM_PE,    0.9f, -1,       0.0f  };
        case ACAO_LIGAR_LUZ:   return { "Mexendo na luz",      POSE_EM_PE,    0.9f, -1,       0.0f  };
        case ACAO_DIRIGIR:     return { "Dirigindo",           POSE_EM_PE,    0.0f, -1,       0.0f  };
        default:               return { "",                    POSE_EM_PE,    0.0f, -1,       0.0f  };
    }
}

std::vector<Acao> Personagem_AcoesDoMovel(int movel)
{
    std::vector<Acao> acoes;
    if (movel < 0 || movel >= (int)g_Moveis.size())
        return acoes;

    switch (g_Moveis[movel].tipo)
    {
        case GELADEIRA:      acoes.push_back(ACAO_COMER);      break;
        case CAMA:           acoes.push_back(ACAO_DORMIR);     break;
        case VASO_SANITARIO: acoes.push_back(ACAO_USAR_VASO);  break;
        case PIA:            acoes.push_back(ACAO_LAVAR_MAOS); break;
        case CADEIRA:        acoes.push_back(ACAO_SENTAR);     break;
        case TELEVISAO:      acoes.push_back(ACAO_LIGAR_TV);   break;
        case LUMINARIA:      acoes.push_back(ACAO_LIGAR_LUZ);  break;
        case CARRO:          acoes.push_back(ACAO_DIRIGIR);    break;
        case SOFA:
            acoes.push_back(ACAO_SENTAR);
            for (const Movel& m : g_Moveis)
                if (m.tipo == TELEVISAO) { acoes.push_back(ACAO_ASSISTIR_TV); break; }
            break;
        default: break;
    }
    return acoes;
}

std::string Personagem_NomeAcao(Acao acao)
{
    switch (acao)
    {
        case ACAO_IR:          return "Vir aqui";
        case ACAO_COMER:       return "Comer";
        case ACAO_DORMIR:      return "Dormir";
        case ACAO_USAR_VASO:   return "Usar o banheiro";
        case ACAO_LAVAR_MAOS:  return "Lavar as maos";
        case ACAO_SENTAR:      return "Sentar";
        case ACAO_ASSISTIR_TV: return "Assistir TV";
        case ACAO_LIGAR_TV:    return g_TVLigada ? "Desligar TV" : "Ligar TV";
        case ACAO_LIGAR_LUZ:   return g_LampadaLigada ? "Apagar luz" : "Acender luz";
        case ACAO_DIRIGIR:     return "Dirigir (evento bonus)";
    }
    return "";
}

std::string Personagem_Atividade()
{
    const Personagem& P = g_Personagem;
    if (P.estado == EST_USANDO)
        return Dados(P.acao).atividade;
    if (P.acao_pendente)
        return "Indo: " + Personagem_NomeAcao(P.acao);
    return "";
}

// --- Cálculo do caminho (A* em grade) ------------------------------------------------
// O chão em volta da casa é dividido em uma grade de células de 25 cm. Uma
// célula é livre se o personagem cabe nela (mesmo teste esfera x caixa da
// colisão). O algoritmo A* encontra o caminho mais curto entre células
// livres, passando pelas portas e contornando móveis e plantas. Depois o
// caminho é "esticado": pontos intermediários desnecessários são removidos
// sempre que o trecho em linha reta entre dois pontos estiver livre.

static bool Colide(glm::vec3 p);

static const float GRADE_X0  = -14.0f;
static const float GRADE_Z0  = -12.0f;
static const float CELULA    = 0.25f;
static const int   GRADE_NX  = 112; // 28 m
static const int   GRADE_NZ  = 104; // 26 m

static glm::vec3 CentroCelula(int i, int j)
{
    return glm::vec3(GRADE_X0 + (i + 0.5f) * CELULA, 0.0f, GRADE_Z0 + (j + 0.5f) * CELULA);
}

static bool CelulaDoPonto(glm::vec3 p, int& i, int& j)
{
    i = (int)std::floor((p.x - GRADE_X0) / CELULA);
    j = (int)std::floor((p.z - GRADE_Z0) / CELULA);
    return i >= 0 && i < GRADE_NX && j >= 0 && j < GRADE_NZ;
}

// true se o segmento de "a" até "b" pode ser percorrido sem colisão
static bool TrechoLivre(glm::vec3 a, glm::vec3 b)
{
    float d = glm::length(b - a);
    int passos = std::max(1, (int)(d / 0.1f));
    for (int k = 1; k <= passos; ++k)
        if (Colide(glm::mix(a, b, (float)k / passos)))
            return false;
    return true;
}

static void MontarRota(glm::vec3 de, glm::vec3 para)
{
    g_Rota.clear();
    para.y = 0.0f;

    int si, sj, gi, gj;
    if (!CelulaDoPonto(de, si, sj) || !CelulaDoPonto(para, gi, gj) || TrechoLivre(de, para))
    {
        g_Rota.push_back(para); // fora da grade ou caminho direto livre
        return;
    }

    // Ocupação das células, calculada só quando necessária
    // (0 = não testada, 1 = livre, 2 = bloqueada)
    std::vector<char> ocupacao(GRADE_NX * GRADE_NZ, 0);
    auto livre = [&](int i, int j) {
        if (i < 0 || i >= GRADE_NX || j < 0 || j >= GRADE_NZ) return false;
        char& o = ocupacao[j * GRADE_NX + i];
        if (o == 0) o = Colide(CentroCelula(i, j)) ? 2 : 1;
        return o == 1;
    };

    // Se o destino está bloqueado (ex: ponto dentro de um móvel), usamos a
    // célula livre mais próxima dele
    bool destino_exato = livre(gi, gj);
    if (!destino_exato)
    {
        float melhor = 1e30f;
        int bi = -1, bj = -1;
        for (int r = 1; r <= 8 && bi < 0; ++r)
            for (int dj = -r; dj <= r; ++dj)
                for (int di = -r; di <= r; ++di)
                    if (std::max(std::abs(di), std::abs(dj)) == r && livre(gi + di, gj + dj))
                    {
                        float d = glm::length(CentroCelula(gi + di, gj + dj) - para);
                        if (d < melhor) { melhor = d; bi = gi + di; bj = gj + dj; }
                    }
        if (bi < 0) { g_Rota.push_back(para); return; }
        gi = bi; gj = bj;
    }

    // A*: custo g = distância percorrida, heurística h = distância em linha reta
    const int N = GRADE_NX * GRADE_NZ;
    std::vector<float> custo(N, 1e30f);
    std::vector<int>   pai(N, -1);
    std::vector<char>  fechado(N, 0);
    typedef std::pair<float, int> Item; // (f = g + h, célula)
    std::priority_queue<Item, std::vector<Item>, std::greater<Item> > abertos;

    int inicio = sj * GRADE_NX + si, fim = gj * GRADE_NX + gi;
    custo[inicio] = 0.0f;
    abertos.push(Item(0.0f, inicio));

    const int   DI[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
    const int   DJ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    const float DC[8] = { 1, 1, 1, 1, 1.4142f, 1.4142f, 1.4142f, 1.4142f };

    bool achou = false;
    while (!abertos.empty())
    {
        int atual = abertos.top().second;
        abertos.pop();
        if (fechado[atual]) continue;
        fechado[atual] = 1;
        if (atual == fim) { achou = true; break; }

        int ci = atual % GRADE_NX, cj = atual / GRADE_NX;
        for (int k = 0; k < 8; ++k)
        {
            int ni = ci + DI[k], nj = cj + DJ[k];
            if (!livre(ni, nj)) continue;
            // Na diagonal, as duas células vizinhas também precisam estar
            // livres (não "corta" quinas de paredes e móveis)
            if (k >= 4 && (!livre(ci + DI[k], cj) || !livre(ci, cj + DJ[k]))) continue;

            int viz = nj * GRADE_NX + ni;
            float g = custo[atual] + DC[k] * CELULA;
            if (g < custo[viz])
            {
                custo[viz] = g;
                pai[viz]   = atual;
                float h = glm::length(CentroCelula(ni, nj) - CentroCelula(gi, gj));
                abertos.push(Item(g + h, viz));
            }
        }
    }

    if (!achou) { g_Rota.push_back(para); return; } // sem caminho: tenta direto

    // Reconstrói o caminho (do fim para o início)
    std::vector<glm::vec3> pontos;
    for (int c = fim; c != -1 && c != inicio; c = pai[c])
        pontos.push_back(CentroCelula(c % GRADE_NX, c / GRADE_NX));
    std::reverse(pontos.begin(), pontos.end());
    if (destino_exato && !pontos.empty())
        pontos.back() = para;

    // Estica o caminho: de cada ponto, pula direto para o ponto mais distante
    // que pode ser alcançado em linha reta
    glm::vec3 atual = de;
    size_t k = 0;
    while (k < pontos.size())
    {
        size_t mais_longe = k;
        for (size_t m = pontos.size() - 1; m > k; --m)
            if (TrechoLivre(atual, pontos[m])) { mais_longe = m; break; }
        g_Rota.push_back(pontos[mais_longe]);
        atual = pontos[mais_longe];
        k = mais_longe + 1;
    }
}

// --- Movimento -------------------------------------------------------------------

void Personagem_Inicializar()
{
    Personagem& P = g_Personagem;
    P.posicao       = glm::vec3(-2.0f, 0.0f, 0.0f);
    P.rotacao_y     = 0.0f;
    P.destino       = P.posicao;
    P.tem_destino   = false;
    P.fase_passo    = 0.0f;
    P.balanco       = 0.0f;
    P.estado        = EST_LIVRE;
    P.acao_pendente = false;
    P.acao          = ACAO_IR;
    P.movel         = -1;
    P.tempo_acao    = 0.0f;
    P.pose          = 0.0f;
}

// Sai imediatamente da ação atual (usado quando chega um comando novo)
static void InterromperAcao()
{
    Personagem& P = g_Personagem;
    if (P.estado != EST_LIVRE)
    {
        P.posicao = P.info.aproximacao;
        P.pose    = 0.0f;
        P.estado  = EST_LIVRE;
    }
    P.acao_pendente = false;
}

void Personagem_DefinirDestino(glm::vec3 destino)
{
    InterromperAcao();
    g_Personagem.destino     = glm::vec3(destino.x, 0.0f, destino.z);
    g_Personagem.tem_destino = true;
    MontarRota(g_Personagem.posicao, destino);
}

void Personagem_IniciarAcao(Acao acao, int movel)
{
    if (movel < 0 || movel >= (int)g_Moveis.size())
        return;

    InterromperAcao();
    Personagem& P = g_Personagem;
    P.acao          = acao;
    P.movel         = movel;
    P.info          = Cena_InfoInteracao(movel);
    P.acao_pendente = true;
    P.destino       = P.info.aproximacao;
    P.tem_destino   = true;
    MontarRota(P.posicao, P.destino);
}

static bool Colide(glm::vec3 p)
{
    return Cena_EsferaColide(glm::vec3(p.x, ALTURA_COLISAO, p.z), RAIO_COLISAO, -1);
}

// Menor diferença entre dois ângulos, no intervalo [-pi, pi]
static float DiferencaAngulo(float de, float para)
{
    float d = std::fmod(para - de + PI, 2.0f * PI);
    if (d < 0.0f) d += 2.0f * PI;
    return d - PI;
}

static void ComecarAcao()
{
    Personagem& P = g_Personagem;
    P.acao_pendente = false;
    P.estado        = EST_USANDO;
    P.tempo_acao    = 0.0f;
    P.posicao       = P.info.aproximacao;

    // Entrou no carro: começa o evento bônus. Ao voltar, o personagem está
    // parado ao lado do carro.
    if (P.acao == ACAO_DIRIGIR)
    {
        P.estado  = EST_LIVRE;
        P.rotacao_y = P.info.rotacao;
        Corrida_Iniciar();
        return;
    }

    // Efeitos imediatos
    if (P.acao == ACAO_LIGAR_TV)    g_TVLigada = !g_TVLigada;
    if (P.acao == ACAO_LIGAR_LUZ)   g_LampadaLigada = !g_LampadaLigada;
    if (P.acao == ACAO_ASSISTIR_TV) g_TVLigada = true;
}

static void AtualizarAcao(float dt, bool interromper)
{
    Personagem& P = g_Personagem;
    DadosAcao d = Dados(P.acao);

    if (P.estado == EST_USANDO)
    {
        P.tempo_acao += dt;
        P.pose = std::min(1.0f, P.pose + 3.0f * dt); // entra na pose em ~0.3 s

        // Vira para a direção da ação
        P.rotacao_y += DiferencaAngulo(P.rotacao_y, P.info.rotacao) * std::min(1.0f, 8.0f * dt);

        // Recupera a necessidade (ganho por segundo * dt)
        bool cheia = false;
        if (d.necessidade >= 0)
        {
            Necessidades_Alterar((Necessidade)d.necessidade, d.ganho * dt);
            if (P.acao == ACAO_ASSISTIR_TV)
                Necessidades_Alterar(CONFORTO, 0.03f * dt);
            cheia = Necessidades_Valor((Necessidade)d.necessidade) >= 1.0f;
        }

        if (interromper || P.tempo_acao >= d.duracao || (cheia && P.tempo_acao > 4.0f))
            P.estado = EST_TERMINANDO;
    }
    else if (P.estado == EST_TERMINANDO)
    {
        P.pose = std::max(0.0f, P.pose - 3.0f * dt);
        if (P.pose <= 0.0f)
            P.estado = EST_LIVRE;
    }
}

void Personagem_Atualizar(float dt, glm::vec2 entrada)
{
    Personagem& P = g_Personagem;

    // Durante uma ação o personagem não anda; o teclado interrompe a ação.
    if (P.estado != EST_LIVRE)
    {
        AtualizarAcao(dt, glm::length(entrada) > 0.0f);
        P.balanco += (0.0f - P.balanco) * std::min(1.0f, 8.0f * dt);
        return;
    }

    // 1) Direção desejada: teclado tem prioridade sobre o clique
    glm::vec3 dir(0.0f);
    if (glm::length(entrada) > 0.0f)
    {
        dir = glm::normalize(glm::vec3(entrada.x, 0.0f, entrada.y));
        P.tem_destino   = false;
        P.acao_pendente = false;
    }
    else if (P.tem_destino && !g_Rota.empty())
    {
        // Próximo ponto da rota (porta ou destino final)
        glm::vec3 falta = g_Rota.front() - P.posicao;
        falta.y = 0.0f;
        float dist = glm::length(falta);
        bool final = (g_Rota.size() == 1);
        if (dist < (final ? 0.05f : 0.15f))
        {
            g_Rota.erase(g_Rota.begin());
            if (g_Rota.empty())
                P.tem_destino = false; // chegou
        }
        else
            dir = falta / dist;
    }
    else
        P.tem_destino = false;

    bool andando = false;
    if (glm::length(dir) > 0.0f)
    {
        // 2) Passo deste quadro: distância = velocidade * delta t. Não
        //    passamos do destino.
        float passo = VELOCIDADE * dt;
        if (P.tem_destino && !g_Rota.empty())
            passo = std::fmin(passo, glm::length(g_Rota.front() - P.posicao));

        glm::vec3 novo = P.posicao + dir * passo;

        // Se o personagem já está sobreposto a algo (ex: um móvel foi criado
        // em cima dele), deixamos ele andar livremente até sair.
        bool preso = Colide(P.posicao);

        // 3) Colisão: tenta o movimento completo; se bater, contorna o
        //    obstáculo andando na perpendicular (sempre para o mesmo lado,
        //    para não ficar indo e voltando); se nada der, para.
        glm::vec3 perp(-dir.z, 0.0f, dir.x);
        if (preso || !Colide(novo))
        {
            P.posicao = novo, andando = true;
            g_LadoDesvio = 0.0f;
            g_TempoDesvio = 0.0f;
        }
        else
        {
            if (g_LadoDesvio == 0.0f)
            {
                // Escolhe o lado livre; se os dois estiverem livres, o que
                // fica mais perto do próximo ponto da rota
                glm::vec3 alvo = g_Rota.empty() ? P.posicao + dir : g_Rota.front();
                glm::vec3 a = P.posicao + perp * passo, b = P.posicao - perp * passo;
                bool livre_a = !Colide(a), livre_b = !Colide(b);
                if (livre_a && livre_b)
                    g_LadoDesvio = (glm::length(alvo - a) <= glm::length(alvo - b)) ? 1.0f : -1.0f;
                else
                    g_LadoDesvio = livre_a ? 1.0f : (livre_b ? -1.0f : 0.0f);
            }

            glm::vec3 lateral = P.posicao + perp * (g_LadoDesvio * passo);
            g_TempoDesvio += dt;
            if (g_LadoDesvio != 0.0f && g_TempoDesvio < 4.0f && !Colide(lateral))
                P.posicao = lateral, andando = true;
            else
            {
                P.tem_destino = false; // sem saída: desiste
                g_LadoDesvio  = 0.0f;
                g_TempoDesvio = 0.0f;
            }
        }

        // 4) Vira suavemente para a direção do movimento
        float alvo = std::atan2(dir.x, dir.z);
        P.rotacao_y += DiferencaAngulo(P.rotacao_y, alvo) * std::fmin(1.0f, VELOCIDADE_GIRO * dt);
    }

    // 5) Chegou (ou parou) indo para um móvel: começa a ação se está perto
    if (P.acao_pendente && !P.tem_destino)
    {
        glm::vec3 falta = P.info.aproximacao - P.posicao;
        falta.y = 0.0f;
        if (glm::length(falta) < 1.0f)
            ComecarAcao();
        else
            P.acao_pendente = false; // caminho bloqueado: desiste
    }

    // 6) Animação de caminhada, também baseada em delta t
    float alvo_balanco = andando ? 1.0f : 0.0f;
    P.balanco += (alvo_balanco - P.balanco) * std::min(1.0f, 8.0f * dt);
    if (andando)
        P.fase_passo += 9.0f * dt;
}

AABB Personagem_AABB()
{
    const glm::vec3& p = g_Personagem.posicao;
    return { p + glm::vec3(-0.3f, 0.0f, -0.3f), p + glm::vec3(0.3f, 1.8f, 0.3f) };
}

// --- Desenho -----------------------------------------------------------------------

void Personagem_Desenhar()
{
    const Personagem& P = g_Personagem;
    bool em_acao = (P.estado != EST_LIVRE);
    DadosAcao d = Dados(P.acao);
    float b = em_acao ? P.pose : 0.0f;     // quanto da pose da ação está aplicado
    float s = b * b * (3.0f - 2.0f * b);   // suavizado

    float sentado = (em_acao && d.pose == POSE_SENTADO) ? s : 0.0f;
    float deitado = (em_acao && d.pose == POSE_DEITADO) ? s : 0.0f;

    // Posição: vai do ponto de aproximação até a pose da ação (ex: em cima da cama)
    glm::vec3 base = em_acao ? glm::mix(P.info.aproximacao, P.info.pose, s) : P.posicao;

    // Modelo hierárquico: cada parte é desenhada relativa ao corpo.
    glm::mat4 corpo = Matrix_Translate(base.x, base.y, base.z)
                    * Matrix_Rotate_Y(P.rotacao_y)
                    * Matrix_Translate(0.0f, -0.35f * sentado + 0.12f * deitado, 0.0f)
                    * Matrix_Rotate_X(-PI / 2.0f * deitado); // deitado de costas

    // Ângulos: caminhada + pose sentada + animação da ação
    float ang = 0.6f * P.balanco * std::sin(P.fase_passo);
    float t   = P.tempo_acao;
    float braco_extra[2] = { 0.0f, 0.0f }; // [0] = esquerdo, [1] = direito
    if (em_acao)
    {
        switch (P.acao)
        {
            case ACAO_COMER:      // leva a mão à boca repetidamente
                braco_extra[1] = s * (-2.3f + 0.4f * std::sin(t * 5.0f));
                braco_extra[0] = s * -0.5f;
                break;
            case ACAO_LAVAR_MAOS: // as duas mãos para frente, esfregando
                braco_extra[0] = s * (-1.1f + 0.15f * std::sin(t * 9.0f));
                braco_extra[1] = s * (-1.1f - 0.15f * std::sin(t * 9.0f));
                break;
            case ACAO_LIGAR_TV:
            case ACAO_LIGAR_LUZ:  // estica o braço até o botão
                braco_extra[1] = -1.4f * std::sin(PI * std::min(1.0f, t / d.duracao));
                break;
            case ACAO_ASSISTIR_TV:
            case ACAO_SENTAR:
            case ACAO_USAR_VASO:
                braco_extra[0] = braco_extra[1] = -0.35f * s; // mãos no colo
                break;
            default: break;
        }
    }

    // Pernas: giram em torno do quadril (sentado: ficam na horizontal)
    for (int lado = -1; lado <= 1; lado += 2)
    {
        glm::mat4 perna = corpo * Matrix_Translate(lado * 0.1f, 0.8f, 0.0f)
                                * Matrix_Rotate_X(lado * ang - PI / 2.0f * sentado);
        Cena_DesenharCaixa(perna, MAT_CALCA, glm::vec3(-0.07f, -0.8f, -0.07f), glm::vec3(0.07f, 0.0f, 0.07f));
        Cena_DesenharCaixa(perna, MAT_CALCA, glm::vec3(-0.07f, -0.8f, -0.07f), glm::vec3(0.07f, -0.72f, 0.12f)); // pé
    }

    // Tronco
    Cena_DesenharCaixa(corpo, MAT_CAMISA, glm::vec3(-0.2f, 0.78f, -0.11f), glm::vec3(0.2f, 1.42f, 0.11f));

    // Braços: giram em torno do ombro, ao contrário das pernas
    for (int lado = -1; lado <= 1; lado += 2)
    {
        float extra = braco_extra[lado > 0 ? 1 : 0];
        glm::mat4 braco = corpo * Matrix_Translate(lado * 0.26f, 1.38f, 0.0f)
                                * Matrix_Rotate_X(-lado * ang + extra);
        Cena_DesenharCaixa(braco, MAT_CAMISA, glm::vec3(-0.05f, -0.55f, -0.05f), glm::vec3(0.05f, 0.04f, 0.05f));
        Cena_DesenharCaixa(braco, MAT_PELE,   glm::vec3(-0.045f, -0.66f, -0.045f), glm::vec3(0.045f, -0.55f, 0.045f)); // mão
    }

    // Pescoço e cabeça
    Cena_DesenharCaixa(corpo, MAT_PELE, glm::vec3(-0.05f, 1.42f, -0.05f), glm::vec3(0.05f, 1.48f, 0.05f));
    glm::mat4 cabeca = corpo * Matrix_Translate(0.0f, 1.6f, 0.0f) * Matrix_Scale(0.13f, 0.15f, 0.13f);
    Cena_DesenharObjeto("the_sphere", cabeca, MAT_PELE);

    // Cabelo: esfera escura um pouco maior, deslocada para trás/cima
    glm::mat4 cabelo = corpo * Matrix_Translate(0.0f, 1.64f, -0.02f) * Matrix_Scale(0.135f, 0.13f, 0.135f);
    Cena_DesenharObjeto("the_sphere", cabelo, MAT_CALCA);
}
