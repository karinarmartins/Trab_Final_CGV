// Salvar e carregar a casa. Veja salvamento.h.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "salvamento.h"
#include "cena.h"
#include "loja.h"
#include "personagem.h"
#include "ui.h"

// Relativo ao executável (bin/Linux ou bin/Release), como as texturas
static const char* ARQUIVO = "../../data/casa_salva.txt";

// Nome de cada TipoMovel no arquivo (mesma ordem do enum, em cena.h)
static const char* NOMES[NUM_TIPOS_MOVEL] = {
    "MESA", "CADEIRA", "SOFA", "CAMA", "GELADEIRA", "BALCAO", "VASO_SANITARIO", "PIA",
    "LUMINARIA", "ESTATUA", "TELEVISAO", "VASO_PLANTA", "CARRO", "LIXEIRA", "LIXO", "CHUVEIRO",
};

static int TipoPeloNome(const std::string& nome)
{
    for (int t = 0; t < NUM_TIPOS_MOVEL; ++t)
        if (nome == NOMES[t])
            return t;
    return -1;
}

bool Salvamento_Salvar()
{
    FILE* f = fopen(ARQUIVO, "w");
    if (!f)
    {
        UI_Aviso("Nao consegui salvar em data/casa_salva.txt", false);
        return false;
    }

    fprintf(f, "# The Simsmulator - casa salva (F5 salva, F9 carrega)\n");
    fprintf(f, "# movel TIPO x y z rotacao_y luz_apagada tv_ligada lixo\n");
    fprintf(f, "moedas %d\n", Loja_Moedas());
    for (const Movel& m : g_Moveis)
        fprintf(f, "movel %s %.3f %.3f %.3f %.4f %d %d %d\n", NOMES[m.tipo],
                m.posicao.x, m.posicao.y, m.posicao.z, m.rotacao_y,
                m.desligado ? 1 : 0, m.tv_ligada ? 1 : 0, m.lixo);
    fclose(f);

    UI_Aviso("Casa salva (" + std::to_string(g_Moveis.size()) + " moveis)", true);
    return true;
}

bool Salvamento_Carregar()
{
    std::ifstream arq(ARQUIVO);
    if (!arq)
    {
        UI_Aviso("Nenhuma casa salva ainda (aperte F5 para salvar)", false);
        return false;
    }

    // Lê tudo primeiro; só troca a casa atual se o arquivo inteiro estiver ok
    std::vector<Movel> moveis;
    int  moedas = Loja_Moedas();
    int  num_linha = 0;
    std::string linha;
    while (std::getline(arq, linha))
    {
        ++num_linha;
        std::istringstream in(linha);
        std::string chave;
        if (!(in >> chave) || chave[0] == '#')
            continue;

        bool ok = true;
        if (chave == "moedas")
            ok = (bool)(in >> moedas);
        else if (chave == "movel")
        {
            std::string nome;
            Movel m = {};
            int apagada = 0, tv = 0;
            ok = (bool)(in >> nome >> m.posicao.x >> m.posicao.y >> m.posicao.z >> m.rotacao_y
                           >> apagada >> tv >> m.lixo);
            int tipo = TipoPeloNome(nome);
            ok = ok && tipo >= 0 && std::isfinite(m.posicao.x) && std::isfinite(m.posicao.z);
            if (ok)
            {
                m.tipo      = (TipoMovel)tipo;
                m.desligado = (apagada != 0);
                m.tv_ligada = (tv != 0);
                moveis.push_back(m);
            }
        }
        else
            ok = false;

        if (!ok)
        {
            fprintf(stderr, "casa_salva.txt, linha %d invalida: %s\n", num_linha, linha.c_str());
            UI_Aviso("Arquivo da casa com erro na linha " + std::to_string(num_linha), false);
            return false;
        }
    }

    // O carro é necessário para o evento bônus: se o arquivo não tem, mantém
    // o atual
    bool tem_carro = false;
    for (const Movel& m : moveis)
        tem_carro = tem_carro || m.tipo == CARRO;
    if (!tem_carro)
        for (const Movel& m : g_Moveis)
            if (m.tipo == CARRO)
                moveis.push_back(m);

    // Os índices dos móveis mudam: o personagem larga o que estava fazendo
    // (e o lixo que estava na mão). Ele fica onde está, a não ser que algum
    // móvel carregado tenha ficado em cima dele.
    glm::vec3 posicao = g_Personagem.posicao;
    float     rotacao = g_Personagem.rotacao_y;
    Personagem_Inicializar();

    g_Moveis = moveis;
    g_MovelDestacado = -1;
    Cena_AtualizarPortas();
    Loja_DefinirMoedas(moedas);

    if (!Cena_EsferaColide(glm::vec3(posicao.x, 0.5f, posicao.z), 0.25f, -1))
    {
        g_Personagem.posicao   = posicao;
        g_Personagem.destino   = posicao;
        g_Personagem.rotacao_y = rotacao;
    }

    UI_Aviso("Casa carregada (" + std::to_string(g_Moveis.size()) + " moveis)", true);
    return true;
}
