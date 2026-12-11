// Personagem: movimento (baseado em delta t), colisão, ações e animação
// esquelética (veja esqueleto.h).

#include <cmath>
#include <algorithm>
#include <queue>
#include <utility>
#include <functional>
#include <glm/glm.hpp>

#include "personagem.h"
#include "necessidades.h"
#include "corrida.h"
#include "matrices.h"
#include "esqueleto.h"
#include "ui.h"
#include "decoracao.h" // índices dos móveis quando um lixo é recolhido
#include "menu.h"
#include "particulas.h" // água do chuveiro, vapor da panela
#include <GLFW/glfw3.h> // glfwGetTime (piscar dos olhos e transições)

Personagem g_Personagem;

// Rota até o destino: pontos intermediários (calculados pelo A*) + o destino final.
static std::vector<glm::vec3> g_Rota;

// Contorno de obstáculos: lado escolhido (+1/-1) enquanto o caminho direto
// estiver bloqueado, e por quanto tempo já está contornando.
static float g_LadoDesvio  = 0.0f;
static float g_TempoDesvio = 0.0f;
static int   g_Replanejamentos = 0; // rotas recalculadas desde o último comando

static const float VELOCIDADE      = 1.6f;  // metros por segundo
static const float FATOR_RAPIDO    = 1.75f; // passo rápido (tecla F): 2.8 m/s
static const float LIMITE_EXAUSTA  = 0.12f; // energia abaixo disso: anda devagar
static const float LIMITE_MAU_HUMOR = 0.25f; // humor abaixo disso: recusa tarefas

bool g_PassoRapido = false;

float Personagem_Velocidade()
{
    // Exausta (energia quase zerada): anda devagar, mesmo no passo rápido
    if (Necessidades_Valor(ENERGIA) < LIMITE_EXAUSTA)
        return VELOCIDADE * 0.6f;
    return g_PassoRapido ? VELOCIDADE * FATOR_RAPIDO : VELOCIDADE;
}

// Panela no balcão, 45 cm à frente da personagem, na altura do tampo
static glm::vec3 PosicaoPanela()
{
    const Personagem& P = g_Personagem;
    glm::vec3 frente(std::sin(P.info.rotacao), 0.0f, std::cos(P.info.rotacao));
    glm::vec3 p = P.info.aproximacao + 0.45f * frente;
    p.y = Cena_AlturaApoio(p.x, p.z, -1);
    return p;
}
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
        case ACAO_RECOLHER_LIXO:    return { "Recolhendo o lixo",         POSE_EM_PE, 1.8f, -1, 0.0f };
        case ACAO_JOGAR_NA_LIXEIRA: return { "Jogando o lixo na lixeira", POSE_EM_PE, 1.3f, -1, 0.0f };
        case ACAO_LEVAR_LIXO_FORA:  return { "Tirando o saco de lixo",    POSE_EM_PE, 1.5f, -1, 0.0f };
        case ACAO_JOGAR_FORA:       return { "Jogando o lixo fora",       POSE_EM_PE, 1.3f, -1, 0.0f };
        case ACAO_TOMAR_BANHO: return { "Tomando banho",       POSE_EM_PE,   10.0f, HIGIENE,  0.14f };
        case ACAO_COZINHAR:    return { "Cozinhando",          POSE_EM_PE,   12.0f, FOME,     0.11f };
        case ACAO_LER:         return { "Lendo um livro",      POSE_SENTADO, 20.0f, DIVERSAO, 0.035f };
        case ACAO_COCHILAR:    return { "Cochilando",          POSE_DEITADO, 15.0f, ENERGIA,  0.03f };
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
        case BALCAO:         acoes.push_back(ACAO_COZINHAR);   break;
        case CHUVEIRO:       acoes.push_back(ACAO_TOMAR_BANHO); break;
        case CAMA:           acoes.push_back(ACAO_DORMIR);     break;
        case VASO_SANITARIO: acoes.push_back(ACAO_USAR_VASO);  break;
        case PIA:            acoes.push_back(ACAO_LAVAR_MAOS); break;
        case CADEIRA:        acoes.push_back(ACAO_SENTAR); acoes.push_back(ACAO_LER); break;
        case TELEVISAO:      acoes.push_back(ACAO_LIGAR_TV);   break;
        case LUMINARIA:      acoes.push_back(ACAO_LIGAR_LUZ);  break;
        case CARRO:          acoes.push_back(ACAO_DIRIGIR);    break;
        case LIXO:           acoes.push_back(ACAO_RECOLHER_LIXO); break;
        case LIXEIRA: // só dá para levar para fora se tem lixo dentro
            if (g_Moveis[movel].lixo > 0)
                acoes.push_back(ACAO_LEVAR_LIXO_FORA);
            break;
        case SOFA:
            acoes.push_back(ACAO_SENTAR);
            acoes.push_back(ACAO_LER);
            acoes.push_back(ACAO_COCHILAR);
            for (const Movel& m : g_Moveis)
                if (m.tipo == TELEVISAO) { acoes.push_back(ACAO_ASSISTIR_TV); break; }
            break;
        default: break;
    }
    return acoes;
}

// Televisão mais próxima do móvel "movel" (o sofá, para "Assistir TV"), ou -1
static int TVMaisProxima(int movel)
{
    int melhor = -1;
    float melhor_d = 1e30f;
    for (size_t i = 0; i < g_Moveis.size(); ++i)
        if (g_Moveis[i].tipo == TELEVISAO)
        {
            float d = glm::length(g_Moveis[i].posicao - g_Moveis[movel].posicao);
            if (d < melhor_d) { melhor_d = d; melhor = (int)i; }
        }
    return melhor;
}

std::string Personagem_NomeAcao(Acao acao, int movel)
{
    bool tem_movel = (movel >= 0 && movel < (int)g_Moveis.size());
    switch (acao)
    {
        case ACAO_IR:          return "Vir aqui";
        case ACAO_COMER:       return "Comer";
        case ACAO_DORMIR:      return "Dormir";
        case ACAO_USAR_VASO:   return "Usar o banheiro";
        case ACAO_LAVAR_MAOS:  return "Lavar as maos";
        case ACAO_SENTAR:      return "Sentar";
        case ACAO_ASSISTIR_TV: return "Assistir TV";
        case ACAO_LIGAR_TV:
            if (!tem_movel) return "Ligar/desligar TV";
            return g_Moveis[movel].tv_ligada ? "Desligar TV" : "Ligar TV";
        case ACAO_LIGAR_LUZ:
            if (!tem_movel) return "Acender/apagar luz";
            return g_Moveis[movel].desligado ? "Acender luz" : "Apagar luz";
        case ACAO_DIRIGIR:     return "Dirigir (evento bonus)";
        case ACAO_RECOLHER_LIXO:    return "Recolher lixo";
        case ACAO_JOGAR_NA_LIXEIRA: return "Jogar na lixeira";
        case ACAO_LEVAR_LIXO_FORA:
            if (tem_movel && g_Moveis[movel].lixo >= CAPACIDADE_LIXEIRA) return "Levar o lixo para fora (cheia)";
            return "Levar o lixo para fora";
        case ACAO_JOGAR_FORA:       return "Jogar o lixo fora";
        case ACAO_TOMAR_BANHO: return "Tomar banho";
        case ACAO_COZINHAR:    return "Cozinhar";
        case ACAO_LER:         return "Ler um livro";
        case ACAO_COCHILAR:    return "Cochilar";
    }
    return "";
}

std::string Personagem_Atividade()
{
    const Personagem& P = g_Personagem;
    if (Necessidades_Morto())
        return "";
    if (P.estado == EST_USANDO)
        return Dados(P.acao).atividade;
    if (P.acao_pendente)
        return "Indo: " + Personagem_NomeAcao(P.acao, P.movel);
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

// A grade cobre a casa e toda a vizinhança (x de -40 a 40, z de -36 a 40),
// para o personagem achar caminho até qualquer lugar do terreno. As células
// só são testadas quando o A* chega nelas.
static const float GRADE_X0  = -40.0f;
static const float GRADE_Z0  = -36.0f;
static const float CELULA    = 0.25f;
static const int   GRADE_NX  = 320; // 80 m
static const int   GRADE_NZ  = 304; // 76 m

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

// true se há uma parede entre "a" e "b" (raio na altura do quadril). Móveis
// não contam. Usado para o personagem nunca usar um móvel "através" de uma
// parede.
static bool ParedeEntre(glm::vec3 a, glm::vec3 b)
{
    a.y = b.y = ALTURA_COLISAO;
    glm::vec3 d = b - a;
    float dist = glm::length(d);
    if (dist < 1e-4f)
        return false;
    Raio r = { a, d / dist };
    return Cena_DistanciaAteParede(r, dist) < dist - 1e-3f;
}

// Ponto livre (onde o personagem cabe) mais perto de "p", sem parede entre
// os dois, procurando em anéis de 5 cm até "alcance" metros. Usado quando o
// ponto ideal está ocupado (ex: o ponto de uso da cadeira fica dentro da
// mesa). Retorna false se não achar.
static bool PontoLivreProximo(glm::vec3 p, float alcance, glm::vec3& livre)
{
    p.y = 0.0f;
    if (!Colide(p)) { livre = p; return true; }
    const float passo = 0.05f;
    for (float r = passo; r <= alcance + 1e-4f; r += passo)
    {
        int n = std::max(8, (int)(2.0f * PI * r / passo));
        for (int k = 0; k < n; ++k)
        {
            float a = 2.0f * PI * k / n;
            glm::vec3 q = p + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * r;
            if (!Colide(q) && !ParedeEntre(p, q))
            {
                livre = q;
                return true;
            }
        }
    }
    return false;
}

static void MontarRotaAStar(glm::vec3 de, glm::vec3 para);

static void MontarRota(glm::vec3 de, glm::vec3 para)
{
    g_Rota.clear();
    Cena_AtualizarPortas();     // portas travadas por móveis bloqueiam o caminho
    Cena_ComecarCacheColisao(); // nada se move durante o cálculo
    MontarRotaAStar(de, para);
    Cena_TerminarCacheColisao();
}

static void MontarRotaAStar(glm::vec3 de, glm::vec3 para)
{
    para.y = 0.0f;

    int si, sj, gi, gj;
    if (!CelulaDoPonto(de, si, sj) || !CelulaDoPonto(para, gi, gj) || TrechoLivre(de, para))
    {
        g_Rota.push_back(para); // fora da grade ou caminho direto livre
        return;
    }

    // Ocupação das células, calculada só quando necessária
    // (0 = não testada, 1 = livre, 2 = bloqueada). Os obstáculos fixos
    // (paredes, vizinhança...) ficam guardados entre um cálculo e outro; os
    // móveis e as portas, que mudam, são testados a cada cálculo.
    static std::vector<char> fixos;
    static unsigned versao_fixos = ~0u;
    if (versao_fixos != Cena_VersaoCenario() || fixos.size() != (size_t)(GRADE_NX * GRADE_NZ))
    {
        fixos.assign(GRADE_NX * GRADE_NZ, 0);
        versao_fixos = Cena_VersaoCenario();
    }
    std::vector<char> ocupacao(GRADE_NX * GRADE_NZ, 0);
    auto livre = [&](int i, int j) {
        if (i < 0 || i >= GRADE_NX || j < 0 || j >= GRADE_NZ) return false;
        int c = j * GRADE_NX + i;
        glm::vec3 p = CentroCelula(i, j);
        glm::vec3 centro(p.x, ALTURA_COLISAO, p.z);
        if (fixos[c] == 0) fixos[c] = Cena_EsferaColideFixos(centro, RAIO_COLISAO) ? 2 : 1;
        if (fixos[c] == 2) return false;
        char& o = ocupacao[c];
        if (o == 0) o = Cena_EsferaColideMoveis(centro, RAIO_COLISAO, -1) ? 2 : 1;
        return o == 1;
    };

    // Se o destino está bloqueado (ex: ponto dentro de um móvel), usamos a
    // célula livre mais próxima dele, desde que não haja parede entre ela e
    // o destino (senão o personagem pararia do outro lado da parede)
    bool destino_exato = livre(gi, gj);
    if (!destino_exato)
    {
        float melhor = 1e30f;
        int bi = -1, bj = -1;
        for (int r = 1; r <= 8 && bi < 0; ++r)
            for (int dj = -r; dj <= r; ++dj)
                for (int di = -r; di <= r; ++di)
                    if (std::max(std::abs(di), std::abs(dj)) == r && livre(gi + di, gj + dj) &&
                        !ParedeEntre(CentroCelula(gi + di, gj + dj), para))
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

    // Estica o caminho: de cada ponto, avança enquanto a linha reta até o
    // próximo ponto continua livre, e só marca um ponto da rota onde ela
    // bate em algo (custo linear no tamanho do caminho)
    glm::vec3 atual = de;
    size_t k = 0;
    while (k < pontos.size())
    {
        size_t m = k;
        while (m + 1 < pontos.size() && TrechoLivre(atual, pontos[m + 1]))
            ++m;
        g_Rota.push_back(pontos[m]);
        atual = pontos[m];
        k = m + 1;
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
    P.tempo_morte   = 0.0f;
    P.carregando_lixo = 0;
    P.lixo_na_mao     = 0;
    g_Rota.clear();
}

// Lixo gerado pelas ações: comer deixa uma embalagem; assistir TV deixa um
// saco de pipoca a cada duas sessões. Chamada quando a ação termina (ou é
// interrompida), se ela durou o suficiente.
static void GerarLixoDaAcao()
{
    static int sessoes_tv = 0;
    Personagem& P = g_Personagem;
    if ((P.acao == ACAO_COMER && P.tempo_acao > 2.0f) || (P.acao == ACAO_COZINHAR && P.tempo_acao > 4.0f))
        Cena_CriarLixo(P.info.aproximacao, 1);
    else if (P.acao == ACAO_ASSISTIR_TV && P.tempo_acao > 8.0f && (++sessoes_tv % 2) == 0)
        Cena_CriarLixo(P.info.aproximacao, 1);
}

// Sai imediatamente da ação atual (usado quando chega um comando novo).
// largar_lixo: se estava levando lixo, larga no chão (vira lixo para
// recolher de novo). As etapas automáticas do lixo não largam.
static void InterromperAcao(bool largar_lixo = true)
{
    Personagem& P = g_Personagem;
    if (P.estado == EST_USANDO)
        GerarLixoDaAcao();
    if (P.estado != EST_LIVRE)
    {
        P.posicao = P.info.aproximacao;
        P.pose    = 0.0f;
        P.estado  = EST_LIVRE;
    }
    P.acao_pendente = false;
    if (largar_lixo && P.carregando_lixo > 0)
    {
        Cena_CriarLixo(P.posicao, P.carregando_lixo);
        P.carregando_lixo = 0;
    }
}

void Personagem_DefinirDestino(glm::vec3 destino)
{
    InterromperAcao();
    g_Personagem.destino     = glm::vec3(destino.x, 0.0f, destino.z);
    g_Personagem.tem_destino = true;
    g_Replanejamentos = 0;
    MontarRota(g_Personagem.posicao, destino);
}

// Anda até o ponto de uso "info" e então faz a ação (sem interromper nada)
static void IrFazer(Acao acao, int movel, const InfoInteracao& info)
{
    Personagem& P = g_Personagem;
    P.acao          = acao;
    P.movel         = movel;
    P.info          = info;
    // Ponto de uso ocupado (ex: cadeira virada para a mesa: a frente dela
    // fica dentro da mesa): usa o ponto livre mais perto do ASSENTO (ao lado
    // da cadeira), e não o mais perto do ponto bloqueado (que poderia ser do
    // outro lado da mesa)
    glm::vec3 livre;
    if (Colide(P.info.aproximacao))
    {
        glm::vec3 assento(P.info.pose.x, 0.0f, P.info.pose.z);
        if (PontoLivreProximo(assento, 1.5f, livre) || PontoLivreProximo(P.info.aproximacao, 0.8f, livre))
            P.info.aproximacao = livre;
    }
    P.acao_pendente = true;
    P.destino       = P.info.aproximacao;
    P.tem_destino   = true;
    g_Replanejamentos = 0;
    MontarRota(P.posicao, P.destino);
}

// Leva o lixo que está na mão até a lixeira da rua
static void IrJogarFora()
{
    InfoInteracao info;
    Cena_PontoLixeiraRua(info.aproximacao, info.rotacao);
    info.pose = info.aproximacao;
    IrFazer(ACAO_JOGAR_FORA, -1, info);
}

// Lixeira da casa mais próxima com espaço para "lixos", ou -1
static int LixeiraComEspaco(int lixos)
{
    int melhor = -1;
    float melhor_d = 1e30f;
    for (size_t i = 0; i < g_Moveis.size(); ++i)
        if (g_Moveis[i].tipo == LIXEIRA && g_Moveis[i].lixo + lixos <= CAPACIDADE_LIXEIRA)
        {
            float d = glm::length(g_Moveis[i].posicao - g_Personagem.posicao);
            if (d < melhor_d) { melhor_d = d; melhor = (int)i; }
        }
    return melhor;
}

// Próxima etapa do lixo, quando uma etapa termina com lixo na mão:
// recolheu um lixo -> lixeira da casa (se tiver espaço); senão, ou se é um
// saco cheio -> lixeira da rua
static void ContinuarLixo()
{
    Personagem& P = g_Personagem;
    if (P.carregando_lixo <= 0)
        return;
    if (P.acao == ACAO_RECOLHER_LIXO && P.carregando_lixo == 1)
    {
        int lixeira = LixeiraComEspaco(1);
        if (lixeira >= 0)
        {
            IrFazer(ACAO_JOGAR_NA_LIXEIRA, lixeira, Cena_InfoInteracao(lixeira));
            return;
        }
        UI_Aviso("Lixeira cheia (ou nenhuma em casa): levando o lixo para fora", false);
    }
    IrJogarFora();
}

void Personagem_IniciarAcao(Acao acao, int movel)
{
    if (movel < 0 || movel >= (int)g_Moveis.size())
        return;

    // De péssimo humor, ela se recusa a fazer o que não é necessidade
    // básica (como nos Sims, que recusam tarefas quando estão chateados)
    bool tarefa = (acao == ACAO_DIRIGIR || acao == ACAO_COZINHAR || acao == ACAO_RECOLHER_LIXO ||
                   acao == ACAO_LEVAR_LIXO_FORA);
    if (tarefa && Necessidades_Humor() < LIMITE_MAU_HUMOR)
    {
        UI_Aviso("Ela esta de pessimo humor e se recusa. Cuide das necessidades dela!", false);
        return;
    }

    InterromperAcao();
    // Se o ponto de uso está ocupado (ex: cadeira encostada na mesa), o
    // personagem usa o ponto livre mais próximo dele (veja IrFazer)
    IrFazer(acao, movel, Cena_InfoInteracao(movel, acao == ACAO_COCHILAR));
}

void Personagem_MovelMovido(int indice)
{
    Personagem& P = g_Personagem;
    if (P.movel != indice || (P.estado == EST_LIVRE && !P.acao_pendente))
        return;
    // Para a ação e fica em pé no ponto onde estava usando o móvel (que é
    // livre: foi escolhido assim em Personagem_IniciarAcao)
    InterromperAcao();
    P.tem_destino = false;
    g_Rota.clear();
}

void Personagem_MovelRemovido(int indice)
{
    Personagem& P = g_Personagem;
    if (P.movel == indice)
    {
        bool usando = (P.estado != EST_LIVRE || P.acao_pendente);
        InterromperAcao();
        if (usando)
        {
            P.tem_destino = false;
            g_Rota.clear();
        }
        P.movel = -1;
    }
    else if (P.movel > indice)
        P.movel -= 1; // os móveis depois dele mudaram de índice
}

static bool Colide(glm::vec3 p)
{
    return Cena_EsferaColide(glm::vec3(p.x, ALTURA_COLISAO, p.z), RAIO_COLISAO, -1);
}

// Colisão "deslizante": se o passo na direção desejada bate em algo, tenta
// andar só no eixo x ou só no eixo z (paredes e caixas são alinhadas aos
// eixos), começando pelo componente maior. Retorna true se andou.
static bool TentarDeslizar(glm::vec3& posicao, glm::vec3 dir, float passo)
{
    glm::vec3 sx(dir.x, 0.0f, 0.0f), sz(0.0f, 0.0f, dir.z);
    glm::vec3 eixos[2] = { sx, sz };
    if (std::fabs(dir.z) > std::fabs(dir.x)) std::swap(eixos[0], eixos[1]);
    for (const glm::vec3& e : eixos)
    {
        float l = glm::length(e);
        if (l < 0.2f) // quase perpendicular ao obstáculo: deslizar não ajuda
            continue;
        glm::vec3 novo = posicao + e * passo;
        if (!Colide(novo))
        {
            posicao = novo;
            return true;
        }
    }
    return false;
}

// Menor diferença entre dois ângulos, no intervalo [-pi, pi]
static float DiferencaAngulo(float de, float para)
{
    float d = std::fmod(para - de + PI, 2.0f * PI);
    if (d < 0.0f) d += 2.0f * PI;
    return d - PI;
}

// Lixo: o efeito de cada etapa acontece no meio da animação, quando a mão
// chega no lixo ou na lixeira (e não no começo da ação). Se a ação for
// interrompida antes, nada acontece.
static bool g_EfeitoLixoFeito = false;

static bool EhAcaoDeLixo(Acao a)
{
    return a == ACAO_RECOLHER_LIXO || a == ACAO_JOGAR_NA_LIXEIRA || a == ACAO_LEVAR_LIXO_FORA || a == ACAO_JOGAR_FORA;
}

static void EfeitoLixo()
{
    Personagem& P = g_Personagem;
    bool valido = (P.movel >= 0 && P.movel < (int)g_Moveis.size());
    if (valido && P.acao == ACAO_RECOLHER_LIXO && g_Moveis[P.movel].tipo == LIXO)
    {
        // Pega o lixo do chão (ele sai da lista de móveis; os índices
        // guardados em outros módulos são ajustados)
        int indice = P.movel;
        P.lixo_na_mao = Cena_VariacaoLixo(g_Moveis[indice].posicao);
        P.carregando_lixo += std::max(1, g_Moveis[indice].lixo);
        g_Moveis.erase(g_Moveis.begin() + indice);
        P.movel = -1;
        Decoracao_MovelRemovido(indice);
        Menu_Fechar();
    }
    if (valido && P.acao == ACAO_JOGAR_NA_LIXEIRA && g_Moveis[P.movel].tipo == LIXEIRA && P.carregando_lixo > 0)
    {
        Movel& lixeira = g_Moveis[P.movel];
        if (lixeira.lixo + P.carregando_lixo <= CAPACIDADE_LIXEIRA)
        {
            lixeira.lixo += P.carregando_lixo;
            P.carregando_lixo = 0;
            if (lixeira.lixo >= CAPACIDADE_LIXEIRA)
                UI_Aviso("A lixeira encheu: leve o lixo para fora", false);
        }
        // (encheu enquanto ela vinha: ContinuarLixo leva para a rua)
    }
    if (valido && P.acao == ACAO_LEVAR_LIXO_FORA && g_Moveis[P.movel].tipo == LIXEIRA)
    {
        P.carregando_lixo += g_Moveis[P.movel].lixo;
        g_Moveis[P.movel].lixo = 0;
    }
    if (P.acao == ACAO_JOGAR_FORA && P.carregando_lixo > 0)
    {
        P.carregando_lixo = 0;
        Cena_SacoNaLixeiraRua();
        Necessidades_Alterar(HIGIENE, 0.05f);
        UI_Aviso("Lixo jogado fora!", true);
    }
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
        P.estado    = EST_LIVRE;
        P.rotacao_y = P.info.rotacao;
        Corrida_Iniciar();
        return;
    }

    // Efeitos imediatos
    bool valido = (P.movel >= 0 && P.movel < (int)g_Moveis.size());
    if (valido && P.acao == ACAO_LIGAR_TV)
        g_Moveis[P.movel].tv_ligada = !g_Moveis[P.movel].tv_ligada;
    if (valido && P.acao == ACAO_LIGAR_LUZ)
        g_Moveis[P.movel].desligado = !g_Moveis[P.movel].desligado;
    if (valido && P.acao == ACAO_ASSISTIR_TV)
    {
        int tv = TVMaisProxima(P.movel); // liga a TV que fica de frente para o sofá
        if (tv >= 0) g_Moveis[tv].tv_ligada = true;
    }

    g_EfeitoLixoFeito = false; // o efeito acontece no meio da animação (EfeitoLixo)

}

static void AtualizarAcao(float dt, bool interromper)
{
    Personagem& P = g_Personagem;
    DadosAcao d = Dados(P.acao);

    if (P.estado == EST_USANDO)
    {
        P.tempo_acao += dt;
        if (EhAcaoDeLixo(P.acao) && !g_EfeitoLixoFeito && P.tempo_acao >= 0.5f * d.duracao)
        {
            g_EfeitoLixoFeito = true;
            EfeitoLixo();
        }
        // Sentar: a pose acompanha a animação de sentar (Sitting_Enter);
        // nas outras ações entra na pose em ~0.3 s
        if (d.pose == POSE_SENTADO)
            P.pose = std::min(1.0f, P.tempo_acao / Esqueleto_Duracao(Esqueleto_Clip("Sitting_Enter")));
        else
            P.pose = std::min(1.0f, P.pose + 3.0f * dt);

        // Vira para a direção da ação
        P.rotacao_y += DiferencaAngulo(P.rotacao_y, P.info.rotacao) * std::min(1.0f, 8.0f * dt);

        // Recupera a necessidade (ganho por segundo * dt)
        bool cheia = false;
        if (d.necessidade >= 0)
        {
            Necessidades_Alterar((Necessidade)d.necessidade, d.ganho * dt);
            if (P.acao == ACAO_ASSISTIR_TV || P.acao == ACAO_LER || P.acao == ACAO_COCHILAR)
                Necessidades_Alterar(CONFORTO, 0.03f * dt);
            cheia = Necessidades_Valor((Necessidade)d.necessidade) >= 1.0f;
        }

        // Sentar e assistir TV não terminam sozinhos: o personagem só
        // levanta quando o jogador manda fazer outra coisa (InterromperAcao)
        bool continua = (P.acao == ACAO_SENTAR || P.acao == ACAO_ASSISTIR_TV || P.acao == ACAO_LER);

        // Efeitos de partículas da ação (tantas por segundo, com dt)
        static float acumulado_agua = 0.0f, acumulado_vapor = 0.0f;
        bool valido = (P.movel >= 0 && P.movel < (int)g_Moveis.size());
        if (P.acao == ACAO_TOMAR_BANHO && valido)
        {
            // Água saindo do chuveiro (posição no sistema do box) e vapor
            const Movel& box = g_Moveis[P.movel];
            glm::mat4 B = Matrix_Translate(box.posicao.x, box.posicao.y, box.posicao.z) * Matrix_Rotate_Y(box.rotacao_y);
            glm::vec3 chuveiro = glm::vec3(B * glm::vec4(0.0f, 1.92f, -0.22f, 1.0f));
            for (acumulado_agua += 160.0f * dt; acumulado_agua >= 1.0f; acumulado_agua -= 1.0f)
                Particulas_Emitir(PART_AGUA, chuveiro, glm::vec3(0.0f, -2.2f, 0.0f), 0.35f, 1);
            for (acumulado_vapor += 5.0f * dt; acumulado_vapor >= 1.0f; acumulado_vapor -= 1.0f)
                Particulas_Emitir(PART_VAPOR, chuveiro - glm::vec3(0.0f, 0.4f, 0.0f), glm::vec3(0.0f, 0.3f, 0.0f), 0.3f, 1);
        }
        if (P.acao == ACAO_COZINHAR && P.tempo_acao > 1.0f)
            for (acumulado_vapor += 9.0f * dt; acumulado_vapor >= 1.0f; acumulado_vapor -= 1.0f)
                Particulas_Emitir(PART_VAPOR, PosicaoPanela() + glm::vec3(0.0f, 0.05f, 0.0f), glm::vec3(0.0f, 0.35f, 0.0f), 0.12f, 1);
        if (interromper || (!continua && (P.tempo_acao >= d.duracao || (cheia && P.tempo_acao > 4.0f))))
        {
            P.estado = EST_TERMINANDO;
            GerarLixoDaAcao();
        }
    }
    else if (P.estado == EST_TERMINANDO)
    {
        // Levantar: acompanha a animação Sitting_Exit
        float rapidez = (d.pose == POSE_SENTADO) ? 1.0f / Esqueleto_Duracao(Esqueleto_Clip("Sitting_Exit")) : 3.0f;
        P.pose = std::max(0.0f, P.pose - rapidez * dt);
        if (P.pose <= 0.0f)
        {
            P.estado = EST_LIVRE;
            ContinuarLixo(); // se está com lixo na mão, segue para a próxima etapa
        }
    }
}

void Personagem_Atualizar(float dt)
{
    Personagem& P = g_Personagem;

    // Morto: para tudo e só anima a queda
    if (Necessidades_Morto())
    {
        if (P.tempo_morte == 0.0f)
        {
            InterromperAcao();
            g_Rota.clear();
            P.tem_destino = false;
        }
        P.tempo_morte += dt;
        P.balanco = 0.0f;
        return;
    }

    // Lixo no chão deixa a casa suja: a Higiene cai mais rápido (por minuto
    // do jogo, por lixo). Com 3 ou mais, um aviso.
    {
        static bool avisou = false;
        int lixo = Cena_LixoNoChao();
        float minutos = dt * (float)Relogio_Velocidade();
        if (lixo > 0)
            Necessidades_Alterar(HIGIENE, -0.0005f * (float)lixo * minutos);
        if (lixo >= 3 && !avisou)
            UI_Aviso("A casa esta suja: recolha o lixo!", false);
        avisou = (lixo >= 3);
    }

    // Durante uma ação o personagem não anda (um novo comando pelo mouse
    // interrompe a ação, veja InterromperAcao)
    if (P.estado != EST_LIVRE)
    {
        AtualizarAcao(dt, false);
        P.balanco += (0.0f - P.balanco) * std::min(1.0f, 8.0f * dt);
        return;
    }

    // 1) Direção desejada: próximo ponto da rota até o destino clicado
    glm::vec3 dir(0.0f);
    if (P.tem_destino && !g_Rota.empty())
    {
        // Próximo ponto da rota (porta ou destino final)
        glm::vec3 falta = g_Rota.front() - P.posicao;
        falta.y = 0.0f;
        float dist = glm::length(falta);
        // Os pontos intermediários também precisam ser alcançados com
        // precisão: a rota foi verificada passando exatamente por eles, e
        // "cortar caminho" faz o personagem raspar nos batentes das portas.
        if (dist < 0.05f)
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
        float passo = Personagem_Velocidade() * dt;
        if (P.tem_destino && !g_Rota.empty())
            passo = std::fmin(passo, glm::length(g_Rota.front() - P.posicao));

        glm::vec3 novo = P.posicao + dir * passo;

        // Se o personagem já está sobreposto a algo (ex: uma porta travou
        // com ele no vão), ele é colocado no ponto livre mais próximo, sem
        // atravessar paredes. Só se não houver nenhum ele anda livremente.
        bool preso = Colide(P.posicao);
        glm::vec3 saida;
        if (preso && PontoLivreProximo(P.posicao, 1.0f, saida))
        {
            P.posicao = saida;
            preso = false;
            novo = P.posicao + dir * passo;
        }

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
        else if (TentarDeslizar(P.posicao, dir, passo))
        {
            andando = true; // deslizou ao longo da parede/móvel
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
            else if (g_Replanejamentos < 2 && P.tem_destino)
            {
                // Preso: recalcula a rota a partir daqui antes de desistir
                ++g_Replanejamentos;
                MontarRota(P.posicao, P.destino);
                g_LadoDesvio  = 0.0f;
                g_TempoDesvio = 0.0f;
            }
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
        // Ao começar, o personagem é colocado no ponto de uso; isso só é
        // permitido se ele está perto E não há parede no meio (senão ele
        // usaria o móvel "através" da parede, ex: de fora da casa).
        glm::vec3 falta = P.info.aproximacao - P.posicao;
        falta.y = 0.0f;
        // Também não pode haver móvel no meio (nada de "atravessar" móveis).
        if (glm::length(falta) < 1.0f && !ParedeEntre(P.posicao, P.info.aproximacao) &&
            TrechoLivre(P.posicao, P.info.aproximacao))
            ComecarAcao();
        else
        {
            P.acao_pendente = false; // caminho bloqueado: desiste
            UI_Aviso("Nao consigo chegar ate la", false);
        }
    }

    // 6) Animação de caminhada, também baseada em delta t
    float alvo_balanco = andando ? 1.0f : 0.0f;
    P.balanco += (alvo_balanco - P.balanco) * std::min(1.0f, 8.0f * dt);
    if (andando)
        // Tempo do clip de andar: acelerado para os passos acompanharem a
        // velocidade do personagem (sem os pés "patinarem" no chão)
        P.fase_passo += dt * Personagem_Velocidade() / std::max(0.1f, Esqueleto_Medidas().velocidade_andar);
}

// Centro do corpo onde ela foi desenhada no último quadro (no banho ela fica
// dentro do box; no vaso, sentada), para a censura (veja bloom.h)
static glm::vec3 g_CentroDesenhado(0.0f);

bool Personagem_MomentoPrivado(glm::vec3& centro)
{
    const Personagem& P = g_Personagem;
    bool privado = (P.acao == ACAO_TOMAR_BANHO || P.acao == ACAO_USAR_VASO) &&
                   P.estado != EST_LIVRE && P.pose > 0.02f && !Necessidades_Morto();
    centro = g_CentroDesenhado;
    return privado;
}

AABB Personagem_AABB()
{
    const glm::vec3& p = g_Personagem.posicao;
    return { p + glm::vec3(-0.3f, 0.0f, -0.3f), p + glm::vec3(0.3f, 1.8f, 0.3f) };
}

// --- Desenho -----------------------------------------------------------------------
// A personagem é desenhada com animação esquelética (esqueleto.cpp). Aqui
// escolhemos a pose: clips da biblioteca de animações (parada, andando,
// sentando, levantando, interagindo, morrendo), misturados entre si, e
// ajustes feitos no código para as ações que não têm clip (comer, lavar as
// mãos) e para apoiar os pés no chão quando o assento é mais baixo.

// Clips usados (índices em esqueleto.cpp)
struct ClipsPersonagem
{
    int parada, andando, sentar, sentada, levantar, interagir, morrer;
};

static const ClipsPersonagem& Clips()
{
    static ClipsPersonagem c = {
        Esqueleto_Clip("Idle_Loop"), Esqueleto_Clip("Walk_Loop"), Esqueleto_Clip("Sitting_Enter"),
        Esqueleto_Clip("Sitting_Idle_Loop"), Esqueleto_Clip("Sitting_Exit"), Esqueleto_Clip("Interact"),
        Esqueleto_Clip("Death01")
    };
    return c;
}

// Transição suave entre estados de animação: quando o estado muda, a pose
// anterior é misturada com a nova durante TEMPO_TRANSICAO segundos
static const float TEMPO_TRANSICAO = 0.25f;

void Personagem_Desenhar()
{
    const Personagem& P = g_Personagem;
    const ClipsPersonagem& C = Clips();
    const MedidasPersonagem& M = Esqueleto_Medidas();
    bool em_acao = (P.estado != EST_LIVRE);
    DadosAcao d = Dados(P.acao);
    float b = em_acao ? P.pose : 0.0f;     // quanto da pose da ação está aplicado
    float s = b * b * (3.0f - 2.0f * b);   // suavizado
    bool morto = Necessidades_Morto();

    float deitado = (em_acao && d.pose == POSE_DEITADO && !morto) ? s : 0.0f;
    float tempo   = (float)glfwGetTime();

    // ---- Posição e orientação do corpo
    glm::vec3 base = P.posicao;
    if (em_acao && !morto)
    {
        glm::vec3 alvo = P.info.pose;
        if (d.pose == POSE_SENTADO)
        {
            // Na animação "sentada" a bacia fica atrás da origem e a parte
            // de baixo do quadril a assento_y de altura: deslocamos o corpo
            // para a bacia ficar sobre o ponto do assento e o quadril
            // apoiado na altura dele (pose.y)
            glm::vec4 atras = Matrix_Rotate_Y(P.info.rotacao) * glm::vec4(0.0f, 0.0f, -M.assento_z, 0.0f);
            alvo = glm::vec3(P.info.pose.x + atras.x, P.info.pose.y - M.assento_y, P.info.pose.z + atras.z);
        }
        else if (d.pose == POSE_EM_PE)
            // em pé: fica onde chegou ("pose" é o objeto); no banho, entra no box
            alvo = (P.acao == ACAO_TOMAR_BANHO) ? P.info.pose : P.info.aproximacao;
        base = glm::mix(P.info.aproximacao, alvo, s);
    }
    g_CentroDesenhado = base + glm::vec3(0.0f, 0.85f, 0.0f); // altura do quadril/peito

    // ---- Animações das ações do lixo (feitas no código, sobre a pose
    // parada): "env" vai de 0 a 1 e volta a 0 ao longo da ação
    float u   = (em_acao && d.duracao > 0.0f) ? glm::clamp(P.tempo_acao / d.duracao, 0.0f, 1.0f) : 0.0f;
    float env = (P.estado == EST_USANDO && !morto) ? std::sin(PI * u) : 0.0f;
    float agacha = 0.0f, tronco = 0.0f, braco = 0.0f, antebraco = 0.0f, pescoco = 0.0f;
    if (em_acao && !morto)
        switch (P.acao)
        {
            case ACAO_RECOLHER_LIXO: // agacha e estica o braço até o chão
                agacha = env; tronco = 0.6f * env; braco = -0.6f * env; antebraco = -0.15f * env; pescoco = 0.3f * env; break;
            case ACAO_JOGAR_NA_LIXEIRA:
            case ACAO_LEVAR_LIXO_FORA: // lixeira baixa: dobra um pouco e estica o braço
                agacha = 0.35f * env; tronco = 0.45f * env; braco = -0.8f * env; antebraco = -0.2f * env; pescoco = 0.2f * env; break;
            case ACAO_JOGAR_FORA: // lixeira da rua (mais alta): braço para a frente
                tronco = 0.2f * env; braco = -1.15f * env; antebraco = -0.35f * env; break;
            default: break;
        }
    // Agachar: o quadril desce "queda"; com coxa e canela do mesmo tamanho L,
    // queda = 2 L (1 - cos(teta)). A coxa vai teta para a frente, a canela 2
    // teta para trás e o pé teta para a frente: os pés continuam no chão.
    float queda = 0.38f * agacha;
    float teta  = std::acos(glm::clamp(1.0f - queda / (2.0f * M.comprimento_coxa), -1.0f, 1.0f));
    base.y -= queda;

    // Morte: fica acinzentado
    if (morto)
    {
        float q = std::min(1.0f, P.tempo_morte * 1.25f);
        glUniform4f(g_highlight_uniform, 0.45f, 0.45f, 0.48f, 0.65f * q);
    }

    // Sombra de contato embaixo do personagem (em pé ou sentado no chão)
    if (deitado < 0.5f && base.y < 0.3f)
        Cena_DesenharSombra(base.x, base.z, 0.32f, 0.32f);

    // Deitado: de costas, girando em volta do eixo x do corpo
    glm::mat4 corpo = Matrix_Translate(base.x, base.y, base.z)
                    * Matrix_Rotate_Y(P.rotacao_y)
                    * Matrix_Translate(0.0f, M.costas * deitado, 0.0f)
                    * Matrix_Rotate_X(-PI / 2.0f * deitado);

    // ---- Pose do esqueleto
    // Estado de animação, para detectar mudanças e fazer a transição
    int estado_anim;
    PoseEsqueleto pose, outra;
    std::vector<AjusteOsso> ajustes;
    if (morto)
    {
        estado_anim = 1;
        Esqueleto_Amostrar(C.morrer, P.tempo_morte, false, pose);
    }
    else if (em_acao && d.pose == POSE_SENTADO)
    {
        estado_anim = 2;
        if (P.estado == EST_TERMINANDO) // levantando
            Esqueleto_Amostrar(C.levantar, (1.0f - P.pose) * Esqueleto_Duracao(C.levantar), false, pose);
        else if (P.pose < 1.0f)         // sentando
            Esqueleto_Amostrar(C.sentar, P.tempo_acao, false, pose);
        else                            // sentada
            Esqueleto_Amostrar(C.sentada, P.tempo_acao - Esqueleto_Duracao(C.sentar), true, pose);

        // Assento mais baixo que o da animação: o corpo desce, então as
        // coxas sobem (joelhos mais altos) e as canelas voltam à mesma
        // inclinação, mantendo os pés no chão
        float desce = glm::clamp(M.assento_y - P.info.pose.y, 0.0f, 0.8f * M.comprimento_coxa);
        float ang   = std::asin(desce / M.comprimento_coxa) * s;
        const char* coxas[2]   = { "thigh_l", "thigh_r" };
        const char* canelas[2] = { "calf_l", "calf_r" };
        for (int k = 0; k < 2; ++k)
        {
            ajustes.push_back({ Esqueleto_Osso(coxas[k]),   glm::vec3(1.0f, 0.0f, 0.0f), -ang });
            ajustes.push_back({ Esqueleto_Osso(canelas[k]), glm::vec3(1.0f, 0.0f, 0.0f),  ang });
        }

        // As mãos ficam apoiadas nas coxas: como as coxas subiram, dobramos
        // um pouco os cotovelos para as mãos subirem junto e não
        // atravessarem as pernas (fator medido na malha da personagem)
        const char* antebracos[2] = { "lowerarm_l", "lowerarm_r" };
        for (int k = 0; k < 2; ++k)
            ajustes.push_back({ Esqueleto_Osso(antebracos[k]), glm::vec3(1.0f, 0.0f, 0.0f), -1.4f * ang });
    }
    else if (em_acao && (P.acao == ACAO_LIGAR_TV || P.acao == ACAO_LIGAR_LUZ))
    {
        estado_anim = 3;
        float t = std::min(1.0f, P.tempo_acao / d.duracao);
        Esqueleto_Amostrar(C.interagir, t * Esqueleto_Duracao(C.interagir), false, pose);
    }
    else
    {
        // Parada / andando (misturadas pela amplitude da caminhada)
        estado_anim = 0;
        Esqueleto_Amostrar(C.parada, tempo, true, pose);
        if (P.balanco > 0.01f)
        {
            Esqueleto_Amostrar(C.andando, P.fase_passo, true, outra);
            Esqueleto_Misturar(pose, outra, glm::clamp(P.balanco, 0.0f, 1.0f), pose);
        }

        // Deitada: na pose "parada" uma perna fica ~30 cm atrás da outra e,
        // com o corpo deitado de costas, ela atravessaria o colchão. As
        // pernas vão para a pose de repouso do esqueleto (retas, alinhadas
        // com o corpo), aos poucos, junto com a rotação do corpo.
        if (deitado > 0.0f)
        {
            PoseEsqueleto repouso, mistura;
            Esqueleto_Amostrar(-1, 0.0f, false, repouso);
            Esqueleto_Misturar(pose, repouso, deitado, mistura);
            static const char* pernas[] = {
                "thigh_l", "calf_l", "foot_l", "ball_l", "ball_leaf_l",
                "thigh_r", "calf_r", "foot_r", "ball_r", "ball_leaf_r"
            };
            for (const char* nome : pernas)
            {
                int i = Esqueleto_Osso(nome);
                if (i >= 0)
                {
                    pose.t[i] = mistura.t[i];
                    pose.q[i] = mistura.q[i];
                }
            }
        }

        // Ações sem clip: braços animados no código (rotação em x = para a
        // frente / para trás, em volta do ombro e do cotovelo)
        glm::vec3 x(1.0f, 0.0f, 0.0f);
        float t = P.tempo_acao;
        if (em_acao && P.acao == ACAO_COMER)
        {
            // Comer pizza: estica o braço e pega a fatia na geladeira (até
            // 0.45 s), traz a mão para a frente do peito (até 0.9 s) e então
            // morde: a mão sobe até a boca e desce, a cada 1.5 s, e a cabeça
            // se inclina um pouco para a comida
            float ombro, cotovelo, cabeca = 0.0f, inclina = 0.0f, para_dentro = 0.0f;
            if (t < 0.45f)
            {
                float a = glm::smoothstep(0.0f, 1.0f, t / 0.45f);
                ombro = -1.2f * a; cotovelo = -0.25f * a; inclina = 0.12f * a;
            }
            else if (t < 0.9f)
            {
                float c = glm::smoothstep(0.0f, 1.0f, (t - 0.45f) / 0.45f);
                ombro = glm::mix(-1.2f, -0.35f, c); cotovelo = glm::mix(-0.25f, -1.15f, c); inclina = 0.12f * (1.0f - c);
            }
            else
            {
                float m = 0.5f - 0.5f * std::cos(2.0f * PI * (t - 0.9f) / 1.5f); // 0 = peito, 1 = boca
                ombro = -(0.35f + 0.55f * m); cotovelo = -(1.15f + 0.85f * m); cabeca = 0.12f * m;
                para_dentro = 0.25f + 0.45f * m;
            }
            // (em volta do eixo vertical: traz o braço para a frente do
            // corpo, para a mão chegar na frente da boca e não ao lado do ombro)
            if (t >= 0.45f && t < 0.9f)
                para_dentro = 0.25f * glm::smoothstep(0.0f, 1.0f, (t - 0.45f) / 0.45f);
            ajustes.push_back({ Esqueleto_Osso("upperarm_r"), x, s * ombro });
            ajustes.push_back({ Esqueleto_Osso("upperarm_r"), glm::vec3(0.0f, 1.0f, 0.0f), s * para_dentro });
            ajustes.push_back({ Esqueleto_Osso("lowerarm_r"), x, s * cotovelo });
            ajustes.push_back({ Esqueleto_Osso("neck_01"),    x, s * cabeca });
            ajustes.push_back({ Esqueleto_Osso("spine_02"),   x, s * inclina });
        }
        else if (agacha > 0.0f || tronco != 0.0f || braco != 0.0f)
        {
            // Lixo: agachar (pernas), inclinar o tronco e esticar o braço direito
            const char* coxas[2] = { "thigh_l", "thigh_r" }, *canelas[2] = { "calf_l", "calf_r" }, *pes[2] = { "foot_l", "foot_r" };
            for (int k = 0; k < 2 && teta > 0.0f; ++k)
            {
                ajustes.push_back({ Esqueleto_Osso(coxas[k]),   x, -teta });
                ajustes.push_back({ Esqueleto_Osso(canelas[k]), x,  2.0f * teta });
                ajustes.push_back({ Esqueleto_Osso(pes[k]),     x, -teta });
            }
            ajustes.push_back({ Esqueleto_Osso("spine_01"),   x, 0.6f * tronco });
            ajustes.push_back({ Esqueleto_Osso("spine_02"),   x, 0.4f * tronco });
            ajustes.push_back({ Esqueleto_Osso("neck_01"),    x, pescoco });
            ajustes.push_back({ Esqueleto_Osso("upperarm_r"), x, braco });
            ajustes.push_back({ Esqueleto_Osso("lowerarm_r"), x, antebraco });
        }
        else if (em_acao && P.acao == ACAO_TOMAR_BANHO) // mãos na cabeça, esfregando o cabelo
        {
            float e = 0.12f * std::sin(t * 7.0f);
            ajustes.push_back({ Esqueleto_Osso("upperarm_l"), x, -s * (2.3f + e) });
            ajustes.push_back({ Esqueleto_Osso("upperarm_r"), x, -s * (2.3f - e) });
            ajustes.push_back({ Esqueleto_Osso("lowerarm_l"), x, -s * 1.9f });
            ajustes.push_back({ Esqueleto_Osso("lowerarm_r"), x, -s * 1.9f });
            ajustes.push_back({ Esqueleto_Osso("neck_01"),    x, -s * 0.25f }); // cabeça para trás, embaixo da água
        }
        else if (em_acao && P.acao == ACAO_COZINHAR) // mexe a panela com a direita, segura com a esquerda
        {
            float giro = std::sin(t * 5.0f);
            ajustes.push_back({ Esqueleto_Osso("upperarm_r"), x, -s * 0.75f });
            ajustes.push_back({ Esqueleto_Osso("upperarm_r"), glm::vec3(0.0f, 1.0f, 0.0f), s * (0.35f + 0.2f * giro) });
            ajustes.push_back({ Esqueleto_Osso("lowerarm_r"), x, -s * (0.9f + 0.2f * std::cos(t * 5.0f)) });
            ajustes.push_back({ Esqueleto_Osso("upperarm_l"), x, -s * 0.55f });
            ajustes.push_back({ Esqueleto_Osso("lowerarm_l"), x, -s * 0.8f });
            ajustes.push_back({ Esqueleto_Osso("spine_02"),   x,  s * 0.12f });
            ajustes.push_back({ Esqueleto_Osso("neck_01"),    x,  s * 0.25f }); // olha para a panela
        }
        else if (em_acao && P.acao == ACAO_LER) // segura o livro na frente do peito
        {
            for (const char* osso : { "upperarm_l", "upperarm_r" })
                ajustes.push_back({ Esqueleto_Osso(osso), x, -s * 0.55f });
            for (const char* osso : { "lowerarm_l", "lowerarm_r" })
                ajustes.push_back({ Esqueleto_Osso(osso), x, -s * 1.25f });
            ajustes.push_back({ Esqueleto_Osso("neck_01"), x, s * 0.3f }); // olha para o livro
        }
        else if (em_acao && P.acao == ACAO_LAVAR_MAOS) // mãos para a frente, esfregando
        {
            ajustes.push_back({ Esqueleto_Osso("upperarm_l"), x, -s * 0.5f });
            ajustes.push_back({ Esqueleto_Osso("upperarm_r"), x, -s * 0.5f });
            ajustes.push_back({ Esqueleto_Osso("lowerarm_l"), x, -s * (1.0f + 0.15f * std::sin(t * 9.0f)) });
            ajustes.push_back({ Esqueleto_Osso("lowerarm_r"), x, -s * (1.0f - 0.15f * std::sin(t * 9.0f)) });
        }
    }

    // Transição: mistura com a última pose do estado anterior
    static int           estado_anterior = -1;
    static PoseEsqueleto pose_anterior;
    static float         inicio_transicao = -10.0f;
    if (estado_anterior != -1 && estado_anim != estado_anterior)
        inicio_transicao = tempo;
    float f = (tempo - inicio_transicao) / TEMPO_TRANSICAO;
    if (f < 1.0f && pose_anterior.t.size() == pose.t.size())
        Esqueleto_Misturar(pose_anterior, pose, f * f * (3.0f - 2.0f * f), pose);
    estado_anterior = estado_anim;
    pose_anterior   = pose;

    // Olhos: somem quando ela pisca (a cada ~3.5 s, por 0.15 s), dorme ou
    // morre; aparecem as pálpebras fechadas pintadas na textura do rosto
    float ciclo = std::fmod(tempo, 3.5f);
    bool olhos_abertos = ciclo > 0.15f && deitado < 0.5f && !morto;

    Esqueleto_Desenhar(corpo, pose, ajustes, olhos_abertos);

    // ---- Objetos na mão direita: presos ao osso da mão (a orientação segue
    // o corpo, para não girar junto com o pulso)
    // ---- Panela no balcão (cozinhando) e livro nas mãos (lendo)
    auto cor_base = [](glm::vec3 c) { glm::vec3 l = glm::pow(c, glm::vec3(2.2f)); glUniform3f(g_base_color_uniform, l.r, l.g, l.b); };
    if (em_acao && P.acao == ACAO_COZINHAR && !morto)
    {
        glm::vec3 p = PosicaoPanela();
        glm::mat4 Pn = Matrix_Translate(p.x, p.y, p.z) * Matrix_Rotate_Y(P.info.rotacao);
        cor_base(glm::vec3(0.18f, 0.18f, 0.20f));
        Cena_DesenharObjeto("the_sphere", Pn * Matrix_Translate(0.0f, 0.03f, 0.0f) * Matrix_Scale(0.14f, 0.03f, 0.14f), MAT_ACO);
        Cena_DesenharCaixa(Pn, MAT_ACO, glm::vec3(0.12f, 0.035f, -0.015f), glm::vec3(0.30f, 0.05f, 0.015f)); // cabo
        cor_base(glm::vec3(0.85f, 0.55f, 0.20f)); // comida dourando
        Cena_DesenharObjeto("the_sphere", Pn * Matrix_Translate(0.0f, 0.05f, 0.0f) * Matrix_Scale(0.11f, 0.015f, 0.11f), MAT_PINTURA);
    }
    if (em_acao && P.acao == ACAO_LER && !morto && P.pose > 0.6f)
    {
        int ml = Esqueleto_Osso("hand_l"), mr = Esqueleto_Osso("hand_r");
        if (ml >= 0 && mr >= 0)
        {
            glm::vec3 a = glm::vec3(corpo * Esqueleto_MatrizOsso(pose, ajustes, ml)[3]);
            glm::vec3 b = glm::vec3(corpo * Esqueleto_MatrizOsso(pose, ajustes, mr)[3]);
            glm::vec3 meio = 0.5f * (a + b);
            glm::mat4 L = Matrix_Translate(meio.x, meio.y + 0.06f, meio.z) * Matrix_Rotate_Y(P.rotacao_y) * Matrix_Rotate_X(-0.6f);
            cor_base(glm::vec3(0.55f, 0.12f, 0.12f)); // capa
            Cena_DesenharCaixa(L, MAT_PINTURA, glm::vec3(-0.12f, -0.015f, -0.09f), glm::vec3(0.12f, 0.0f, 0.09f));
            cor_base(glm::vec3(0.95f, 0.93f, 0.85f)); // páginas abertas
            Cena_DesenharCaixa(L, MAT_PINTURA, glm::vec3(-0.115f, 0.0f, -0.085f), glm::vec3(0.115f, 0.012f, 0.085f));
        }
    }

    static int osso_mao = Esqueleto_Osso("hand_r");
    bool comendo = em_acao && P.acao == ACAO_COMER && P.tempo_acao > 0.4f && !morto;
    if ((P.carregando_lixo > 0 || comendo) && !morto && osso_mao >= 0)
    {
        glm::vec3 mao = glm::vec3(corpo * Esqueleto_MatrizOsso(pose, ajustes, osso_mao)[3]);
        glm::mat4 M = Matrix_Translate(mao.x, mao.y, mao.z) * Matrix_Rotate_Y(P.rotacao_y);
        auto cor = [](glm::vec3 c) { glm::vec3 l = glm::pow(c, glm::vec3(2.2f)); glUniform3f(g_base_color_uniform, l.r, l.g, l.b); };
        if (comendo)
        {
            // Fatia de pizza segura pela borda, com a ponta virada para cima
            // e para o rosto. Cada mordida (no alto do movimento) tira um
            // pedaço da ponta (base_color.r = fração comida, veja MAT_PIZZA)
            int mordidas = (P.tempo_acao < 0.9f) ? 0 : (int)((P.tempo_acao - 0.9f) / 1.5f + 0.5f);
            float comido = std::min(0.75f, 0.18f * mordidas);
            const float L = 0.17f;
            glUniform3f(g_base_color_uniform, comido, 0.0f, 0.0f);
            glm::mat4 F = M * Matrix_Translate(0.0f, -0.02f, 0.03f) * Matrix_Rotate_X(0.95f) * Matrix_Translate(0.0f, 0.0f, -(0.5f * L - 0.03f));
            Cena_DesenharCaixa(F, MAT_PIZZA, glm::vec3(-0.075f, -0.006f, -0.5f * L), glm::vec3(0.075f, 0.006f, 0.5f * L));
        }
        else if (P.carregando_lixo > 1)
        {
            // Saco de lixo pendurado na mão (o nó fica na mão)
            cor(glm::vec3(0.10f, 0.10f, 0.11f));
            Cena_DesenharObjeto("the_sphere", M * Matrix_Translate(0.0f, -0.04f, 0.02f) * Matrix_Scale(0.04f, 0.06f, 0.04f), MAT_PLASTICO);
            Cena_DesenharObjeto("the_sphere", M * Matrix_Translate(0.0f, -0.3f, 0.02f) * Matrix_Scale(0.19f, 0.23f, 0.17f), MAT_PLASTICO);
        }
        else if (P.lixo_na_mao == 0)
        {
            // Caixa de pizza segura pela beirada, em pé ao lado da mão
            glm::mat4 C = M * Matrix_Translate(0.0f, -0.02f, 0.03f) * Matrix_Rotate_Z(1.4f);
            cor(glm::vec3(0.80f, 0.64f, 0.45f));
            Cena_DesenharCaixa(C, MAT_PAPELAO, glm::vec3(-0.17f, -0.02f, -0.17f), glm::vec3(0.17f, 0.025f, 0.17f));
        }
        else if (P.lixo_na_mao == 1)
        {
            // Lata na mão
            cor(glm::vec3(0.80f, 0.12f, 0.12f));
            Cena_DesenharCaixa(M, MAT_ACO, glm::vec3(-0.035f, -0.1f, -0.005f), glm::vec3(0.035f, 0.03f, 0.065f));
        }
        else
        {
            // Pacote de salgadinho amassado
            cor(glm::vec3(0.95f, 0.75f, 0.10f));
            Cena_DesenharObjeto("the_sphere", M * Matrix_Translate(0.0f, -0.05f, 0.04f) * Matrix_Scale(0.09f, 0.11f, 0.04f), MAT_PLASTICO);
        }
    }

    glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
}
