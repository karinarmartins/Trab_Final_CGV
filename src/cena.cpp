// Montagem e desenho da cena: casa (piso, paredes, portas), jardim e móveis.
//
// Unidades em metros. A casa ocupa x em [-6, 6] e z em [-4, 4], com o piso em
// y = 0. Cômodos:
//   - Sala + cozinha: x em [-6, 1]
//   - Quarto:         x em [ 1, 6], z em [-4, 1]
//   - Banheiro:       x em [ 1, 6], z em [ 1, 4]
// Não há teto, para a câmera poder ver a casa de cima (como no The Sims).
// A porta de entrada fica na parede sul (z = 4) e dá para a calçada.

#include <cmath>
#include <cstdio>
#include <algorithm>
#include <string>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "cena.h"
#include "matrices.h"
#include "necessidades.h" // relógio do jogo (ciclo do dia)
#include "corrida.h"      // modelo do carro

std::vector<Movel> g_Moveis;
int  g_MovelDestacado = -1;
bool g_DestaqueValido = true;

// Peças fixas da casa e do jardim (pisos, paredes, calçada, gramado). Montadas
// uma vez em Cena_Inicializar() e usadas tanto para desenhar quanto para colisão.
struct PecaCasa
{
    int  material;
    AABB caixa;
    bool solida; // paredes são obstáculos; pisos, calçada e gramado não
};
static std::vector<PecaCasa> g_PecasCasa;

// Árvores e arbustos: instâncias do mesmo "billboard" (dois planos cruzados
// com a textura de folhagem), em tamanhos diferentes.
struct Planta
{
    glm::vec3 posicao;
    float     altura;
    float     raio_colisao; // tronco/base, para o personagem não atravessar
};
static std::vector<Planta> g_Plantas;

// Portas: giram em torno da dobradiça e abrem sozinhas quando o personagem
// se aproxima (animação baseada em delta t).
struct Porta
{
    glm::vec3 dobradica;
    float     rotacao_base; // porta fechada
    float     sentido;      // +1 ou -1: para que lado abre
    int       eixo_parede;  // 0 = parede no plano x = const, 2 = plano z = const
    float     angulo;       // 0 = fechada, ~pi/2 = aberta
    float     angulo_max;   // até onde a folha abre sem bater em um móvel
};
static std::vector<Porta> g_Portas;

static const float LARGURA_PORTA = 1.0f;
static const float ALTURA_PORTA  = 2.08f;
static const float PI_PORTA      = 3.14159265f;
static const float ANGULO_ABERTA = PI_PORTA * 0.48f; // porta totalmente aberta
// Ângulo mínimo para o personagem passar: a folha aberta a um ângulo a ocupa
// cos(a) * LARGURA_PORTA do vão; sobram ~0.55 m livres a partir de ~63 graus.
static const float ANGULO_PASSAGEM = 1.1f;

// Limites internos da casa (móveis precisam ficar aqui dentro)
static const AABB AREA_INTERNA = { glm::vec3(-6.0f, -1.0f, -4.0f), glm::vec3(6.0f, 10.0f, 4.0f) };

static const float ALTURA_PAREDE = 2.6f;
static const float PI = 3.14159265f;


static float g_TempoCena = 0.0f; // usado na imagem animada da TV

// ---------------------------------------------------------------------------
// Funções auxiliares de desenho

static void EnviarModelo(const glm::mat4& model, int material, glm::vec3 escala)
{
    glUniformMatrix4fv(g_model_uniform, 1, GL_FALSE, glm::value_ptr(model));
    glUniform1i(g_object_id_uniform, material);
    // A escala é usada no shader para repetir a textura conforme o tamanho
    // real da peça, sem esticar a imagem.
    glUniform3f(g_object_scale_uniform, escala.x, escala.y, escala.z);
}

// Desenha uma caixa que vai de "min" até "max", nas coordenadas do sistema
// definido por "base" (identidade = coordenadas do mundo).
void Cena_DesenharCaixa(const glm::mat4& base, int material, glm::vec3 min, glm::vec3 max)
{
    glm::vec3 tam = max - min;
    // O cubo unitário (cube.obj) tem base em y = 0 e centro em x = z = 0.
    glm::mat4 model = base
                    * Matrix_Translate((min.x + max.x) / 2.0f, min.y, (min.z + max.z) / 2.0f)
                    * Matrix_Scale(tam.x, tam.y, tam.z);
    EnviarModelo(model, material, tam);
    DrawVirtualObject("the_cube");
}

void Cena_DesenharObjeto(const char* nome, const glm::mat4& model, int material)
{
    EnviarModelo(model, material, glm::vec3(1.0f));
    DrawVirtualObject(nome);
}

static void Caixa(const glm::mat4& base, int material, glm::vec3 min, glm::vec3 max)
{
    Cena_DesenharCaixa(base, material, min, max);
}

void Cena_DesenharSombra(float x, float z, float rx, float rz)
{
    // Esfera bem achatada, 6 mm acima do piso. Desenhada com transparência
    // (blending) e sem escrever no Z-buffer, para não esconder nada.
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glm::mat4 model = Matrix_Translate(x, 0.006f, z) * Matrix_Scale(rx, 0.001f, rz);
    Cena_DesenharObjeto("the_sphere", model, MAT_SOMBRA);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

// Peça fixa: guardada na lista (é desenhada depois, em DesenharCasa)
static void Caixa(int material, glm::vec3 min, glm::vec3 max)
{
    bool solida = (material == MAT_PAREDE_INTERNA || material == MAT_PAREDE_TIJOLO);
    g_PecasCasa.push_back({material, {min, max}, solida});
}

// Parede externa: tijolo por fora e reboco pintado no lado de dentro.
// "dentro" é o eixo (0 = x, 2 = z) e o sentido (+1/-1) que aponta para o
// interior da casa.
static void ParedeExterna(glm::vec3 min, glm::vec3 max, int eixo, float sentido)
{
    Caixa(MAT_PAREDE_TIJOLO, min, max);

    const float e = 0.02f; // espessura do reboco
    glm::vec3 rmin = min, rmax = max;
    if (sentido > 0) { rmin[eixo] = max[eixo];     rmax[eixo] = max[eixo] + e; }
    else             { rmin[eixo] = min[eixo] - e; rmax[eixo] = min[eixo];     }
    Caixa(MAT_PAREDE_INTERNA, rmin, rmax);
}

// ---------------------------------------------------------------------------
// Casa e jardim

static void ConstruirCasa()
{
    g_PecasCasa.clear();
    const float H = ALTURA_PAREDE;

    // Gramado em volta da casa (levemente abaixo do piso para evitar z-fighting)
    Caixa(MAT_GRAMA, glm::vec3(-30.0f, -0.10f, -30.0f), glm::vec3(30.0f, -0.01f, 30.0f));

    // Calçada de pedra: caminho da porta de entrada até a rua e passeio da rua
    Caixa(MAT_PEDRA, glm::vec3(-3.3f,  -0.06f, 4.2f),  glm::vec3(-1.7f, -0.005f, 10.0f));
    Caixa(MAT_PEDRA, glm::vec3(-30.0f, -0.06f, 10.0f), glm::vec3(30.0f, -0.005f, 11.6f));

    // Rua de asfalto depois da calçada, com a faixa central tracejada. O
    // carro do personagem fica estacionado nela (evento bônus).
    Caixa(MAT_ASFALTO, glm::vec3(-30.0f, -0.06f, 11.6f), glm::vec3(30.0f, -0.007f, 17.6f));
    for (float x = -29.0f; x < 29.0f; x += 4.0f)
        Caixa(MAT_FAIXA, glm::vec3(x, -0.03f, 14.52f), glm::vec3(x + 2.0f, -0.002f, 14.68f));

    // Pisos
    Caixa(MAT_PISO_MADEIRA, glm::vec3(-6.0f, -0.05f, -4.0f), glm::vec3(1.0f, 0.0f, 4.0f)); // sala + cozinha
    Caixa(MAT_PISO_MADEIRA, glm::vec3( 1.0f, -0.05f, -4.0f), glm::vec3(6.0f, 0.0f, 1.0f)); // quarto
    Caixa(MAT_PISO_AZULEJO, glm::vec3( 1.0f, -0.05f,  1.0f), glm::vec3(6.0f, 0.0f, 4.0f)); // banheiro

    // Parede norte (z = -4), com janela na sala em x em [-4, -2]
    ParedeExterna(glm::vec3(-6.2f, 0.0f, -4.2f), glm::vec3(-4.0f, H,    -4.0f), 2, +1);
    ParedeExterna(glm::vec3(-2.0f, 0.0f, -4.2f), glm::vec3( 6.2f, H,    -4.0f), 2, +1);
    ParedeExterna(glm::vec3(-4.0f, 0.0f, -4.2f), glm::vec3(-2.0f, 0.9f, -4.0f), 2, +1); // abaixo da janela
    ParedeExterna(glm::vec3(-4.0f, 2.0f, -4.2f), glm::vec3(-2.0f, H,    -4.0f), 2, +1); // acima da janela

    // Parede sul (z = 4), com a porta de entrada em x em [-3, -2]
    ParedeExterna(glm::vec3(-6.2f, 0.0f, 4.0f), glm::vec3(-3.0f, H, 4.2f), 2, -1);
    ParedeExterna(glm::vec3(-2.0f, 0.0f, 4.0f), glm::vec3( 6.2f, H, 4.2f), 2, -1);
    ParedeExterna(glm::vec3(-3.0f, 2.1f, 4.0f), glm::vec3(-2.0f, H, 4.2f), 2, -1);

    // Paredes oeste (x = -6) e leste (x = 6)
    ParedeExterna(glm::vec3(-6.2f, 0.0f, -4.0f), glm::vec3(-6.0f, H, 4.0f), 0, +1);
    ParedeExterna(glm::vec3( 6.0f, 0.0f, -4.0f), glm::vec3( 6.2f, H, 4.0f), 0, -1);

    // Parede interna x = 1 (separa a sala do quarto e do banheiro), com duas portas
    const float x0 = 0.94f, x1 = 1.06f;
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x0, 0.0f, -4.0f), glm::vec3(x1, H,    -2.6f));
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x0, 2.1f, -2.6f), glm::vec3(x1, H,    -1.6f)); // porta do quarto
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x0, 0.0f, -1.6f), glm::vec3(x1, H,     2.0f));
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x0, 2.1f,  2.0f), glm::vec3(x1, H,     3.0f)); // porta do banheiro
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x0, 0.0f,  3.0f), glm::vec3(x1, H,     4.0f));

    // Parede interna z = 1 (separa o quarto do banheiro)
    Caixa(MAT_PAREDE_INTERNA, glm::vec3(x1, 0.0f, 0.94f), glm::vec3(6.0f, H, 1.06f));

    // Portas (a dobradiça fica em um dos lados do vão)
    g_Portas.clear();
    g_Portas.push_back({ glm::vec3(-3.0f, 0.0f,  4.1f),  0.0f,      +1.0f, 2, 0.0f, ANGULO_ABERTA }); // entrada: abre para dentro
    g_Portas.push_back({ glm::vec3( 1.0f, 0.0f, -2.6f), -PI / 2.0f, +1.0f, 0, 0.0f, ANGULO_ABERTA }); // quarto
    g_Portas.push_back({ glm::vec3( 1.0f, 0.0f,  3.0f),  PI / 2.0f, -1.0f, 0, 0.0f, ANGULO_ABERTA }); // banheiro
}

static void ConstruirJardim()
{
    g_Plantas.clear();

    // Arbustos na frente da casa, dos dois lados do caminho
    const float arbustos_x[] = { -5.6f, -4.6f, -0.9f, 0.4f, 1.7f, 3.0f, 4.3f, 5.6f };
    for (float x : arbustos_x)
        g_Plantas.push_back({ glm::vec3(x, 0.0f, 5.0f), 1.8f, 0.3f });

    // Arbustos nas laterais
    for (float z = -3.0f; z <= 3.1f; z += 2.0f)
    {
        g_Plantas.push_back({ glm::vec3(-7.0f, 0.0f, z), 1.8f, 0.3f });
        g_Plantas.push_back({ glm::vec3( 7.0f, 0.0f, z), 1.8f, 0.3f });
    }

    // Árvores
    g_Plantas.push_back({ glm::vec3(-10.0f, 0.0f, -2.0f), 7.0f, 0.4f });
    g_Plantas.push_back({ glm::vec3(  9.5f, 0.0f,  6.5f), 8.0f, 0.4f });
    g_Plantas.push_back({ glm::vec3( -9.0f, 0.0f,  7.5f), 6.5f, 0.4f });
    g_Plantas.push_back({ glm::vec3(  4.0f, 0.0f, -8.0f), 7.5f, 0.4f });
}

bool g_ParedesRecortadas = true;
static glm::vec3 g_PosicaoCamera(0.0f, 10.0f, 0.0f);
static const float ALTURA_RECORTE = 0.3f;

void Cena_DefinirPosicaoCamera(glm::vec3 posicao)
{
    g_PosicaoCamera = posicao;
}

// true se uma parede no plano (eixo = coordenada) está "na frente" da casa,
// isto é, se a câmera e o centro da casa (origem) estão em lados opostos dela.
static bool ParedeNaFrente(int eixo, float coordenada)
{
    if (!g_ParedesRecortadas)
        return false;
    return (g_PosicaoCamera[eixo] - coordenada) * (0.0f - coordenada) < 0.0f;
}

// Caixa da peça como ela aparece na tela. Uma parede na frente da casa é
// recortada (fica baixa). Retorna false se a peça some por completo (ex: o
// pedaço de parede acima de uma porta).
static bool CaixaVisivel(const PecaCasa& p, AABB& caixa)
{
    caixa = p.caixa;
    if (!p.solida)
        return true;

    glm::vec3 c   = (p.caixa.min + p.caixa.max) * 0.5f;
    glm::vec3 tam = p.caixa.max - p.caixa.min;
    int eixo = (tam.x < tam.z) ? 0 : 2; // eixo "fino" define o plano da parede

    if (!ParedeNaFrente(eixo, c[eixo]))
        return true;

    if (caixa.min.y >= ALTURA_RECORTE)
        return false;
    caixa.max.y = std::min(caixa.max.y, ALTURA_RECORTE);
    return true;
}

static void DesenharCasa()
{
    AABB caixa;
    for (const PecaCasa& p : g_PecasCasa)
        if (CaixaVisivel(p, caixa))
            Cena_DesenharCaixa(Matrix_Identity(), p.material, caixa.min, caixa.max);
}

static void DesenharPortas()
{
    for (const Porta& p : g_Portas)
    {
        // A porta some junto com a parede quando esta é recortada
        if (ParedeNaFrente(p.eixo_parede, p.dobradica[p.eixo_parede]))
            continue;

        glm::mat4 M = Matrix_Translate(p.dobradica.x, p.dobradica.y, p.dobradica.z)
                    * Matrix_Rotate_Y(p.rotacao_base + p.sentido * p.angulo);

        // Folha da porta (de x = 0, na dobradiça, até x = LARGURA_PORTA)
        Caixa(M, MAT_MADEIRA, glm::vec3(0.02f, 0.0f, -0.025f), glm::vec3(LARGURA_PORTA - 0.02f, ALTURA_PORTA, 0.025f));

        // Maçanetas dos dois lados (metal com brilho especular: Blinn-Phong)
        for (int lado = -1; lado <= 1; lado += 2)
        {
            float z0 = lado * 0.025f, z1 = lado * 0.07f;
            Caixa(M, MAT_METAL, glm::vec3(0.86f, 0.99f, std::min(z0, z1)), glm::vec3(0.88f, 1.01f, std::max(z0, z1))); // haste
            Caixa(M, MAT_METAL, glm::vec3(0.76f, 0.98f, std::min(z1, z1 - lado * 0.025f)),
                                glm::vec3(0.88f, 1.02f, std::max(z1, z1 - lado * 0.025f)));                           // alavanca
        }
    }
}

static void DesenharPlantas()
{
    for (const Planta& p : g_Plantas)
    {
        // Dois planos cruzados com a textura de folhagem. O fundo azul da
        // imagem é descartado no fragment shader. A árvore ocupa só a parte
        // central da imagem; a base dela fica a ~18% da altura do plano.
        float h = p.altura;
        float w = h;
        glm::mat4 base = Matrix_Translate(p.posicao.x, p.posicao.y - 0.18f * h, p.posicao.z);
        Caixa(base,                              MAT_FOLHAGEM, glm::vec3(-w / 2, 0.0f, -0.002f), glm::vec3(w / 2, h, 0.002f));
        Caixa(base * Matrix_Rotate_Y(PI / 2.0f), MAT_FOLHAGEM, glm::vec3(-w / 2, 0.0f, -0.002f), glm::vec3(w / 2, h, 0.002f));
    }
}

// ---------------------------------------------------------------------------
// Móveis: modelos 3D (malhas poligonais) do Furniture Kit da Kenney,
// convertidos por tools/converter_modelos.py para data/models/. Cada arquivo
// foi separado em objetos por material ("sofa_carpet", "sofa_wood"...), e
// cada material recebe uma das texturas do jogo (veja MaterialDaParte).
//
// Coordenadas locais de cada móvel: base no chão (y = 0), centrado em
// x = z = 0 e com a "frente" virada para +z.

struct ParteModelo
{
    std::string objeto;   // nome em g_VirtualScene
    int         material; // material do jogo usado para desenhar a parte
};

struct ModeloDoMovel
{
    std::vector<ParteModelo> partes;
    glm::mat4                deslocamento; // posição do modelo dentro do móvel
    std::string              nome;
};

static std::vector<ModeloDoMovel> g_Modelos[NUM_TIPOS_MOVEL];
static AABB  g_CaixaLocal[NUM_TIPOS_MOVEL];
static float g_AlturaLampada = 1.65f; // centro da cúpula da luminária
static float g_AlturaColchao = 0.5f;  // topo do colchão da cama
static AABB  g_CaixaTela;            // tela do aparelho de TV (no sistema do móvel TELEVISAO)

bool Cena_EhEnfeite(TipoMovel tipo)
{
    return tipo == ESTATUA || tipo == VASO_PLANTA;
}

// Material do jogo para cada material da Kenney
static int MaterialDaParte(const std::string& kenney)
{
    if (kenney == "wood" || kenney == "woodDark")     return MAT_MADEIRA;
    if (kenney == "carpet" || kenney == "carpetDarker" || kenney == "fur") return MAT_TECIDO;
    if (kenney == "carpetWhite")                      return MAT_TECIDO_CLARO;
    if (kenney == "_defaultMat")                      return MAT_CERAMICA;
    if (kenney == "lamp")                             return MAT_LAMPADA;
    if (kenney == "plant")                            return MAT_PLANTA;
    return MAT_METAL; // metal, metalDark, metalLight, glass
}

// Caixa (no sistema do móvel) de todas as partes de um modelo
static AABB CaixaDoModelo(const ModeloDoMovel& md)
{
    AABB res = { glm::vec3(1e30f), glm::vec3(-1e30f) };
    for (const ParteModelo& p : md.partes)
    {
        glm::vec3 bmin, bmax;
        GetVirtualObjectBBox(p.objeto.c_str(), bmin, bmax);
        for (int i = 0; i < 8; ++i)
        {
            glm::vec4 c((i & 1) ? bmax.x : bmin.x, (i & 2) ? bmax.y : bmin.y, (i & 4) ? bmax.z : bmin.z, 1.0f);
            glm::vec3 w = glm::vec3(md.deslocamento * c);
            res.min = glm::min(res.min, w);
            res.max = glm::max(res.max, w);
        }
    }
    return res;
}

static ModeloDoMovel Modelo(const std::string& nome, glm::mat4 deslocamento = Matrix_Identity())
{
    ModeloDoMovel md;
    md.nome = nome;
    md.deslocamento = deslocamento;
    for (const std::string& objeto : ObjetosComPrefixo(nome + "_"))
        md.partes.push_back({ objeto, MaterialDaParte(objeto.substr(nome.size() + 1)) });
    return md;
}

static void PrepararModelos()
{
    for (int t = 0; t < NUM_TIPOS_MOVEL; ++t)
        g_Modelos[t].clear();

    g_Modelos[MESA].push_back(Modelo("mesa"));
    g_Modelos[CADEIRA].push_back(Modelo("cadeira"));
    g_Modelos[SOFA].push_back(Modelo("sofa"));
    g_Modelos[CAMA].push_back(Modelo("cama"));
    g_Modelos[GELADEIRA].push_back(Modelo("geladeira"));
    g_Modelos[VASO_SANITARIO].push_back(Modelo("vaso"));
    g_Modelos[PIA].push_back(Modelo("pia"));
    g_Modelos[LUMINARIA].push_back(Modelo("luminaria"));
    g_Modelos[VASO_PLANTA].push_back(Modelo("planta"));

    // Balcão da cozinha: armário + pia de cozinha lado a lado
    g_Modelos[BALCAO].push_back(Modelo("armario",     Matrix_Translate(-0.43f, 0.0f, 0.0f)));
    g_Modelos[BALCAO].push_back(Modelo("cozinha_pia", Matrix_Translate( 0.43f, 0.0f, 0.0f)));

    // Televisão: rack + aparelho em cima dele
    ModeloDoMovel rack = Modelo("rack_tv");
    float altura_rack = CaixaDoModelo(rack).max.y;
    g_Modelos[TELEVISAO].push_back(rack);
    // O modelo da TV vem com a tela virada para -z (o suporte fica em +z);
    // giramos 180 graus para a tela ficar na frente do móvel (+z), como o rack
    ModeloDoMovel tv = Modelo("televisao", Matrix_Translate(0.0f, altura_rack, -0.05f) * Matrix_Rotate_Y(PI));
    g_Modelos[TELEVISAO].push_back(tv);

    // Caixa só da tela (a parte "televisao_metal" do modelo), onde fica a
    // placa com a imagem animada
    ModeloDoMovel so_tela = tv;
    so_tela.partes.clear();
    for (const ParteModelo& p : tv.partes)
        if (p.objeto == "televisao_metal")
            so_tela.partes.push_back(p);
    g_CaixaTela = so_tela.partes.empty() ? CaixaDoModelo(tv) : CaixaDoModelo(so_tela);

    // Caixa local de cada tipo = união das caixas dos seus modelos
    for (int t = 0; t < NUM_TIPOS_MOVEL; ++t)
    {
        if (g_Modelos[t].empty())
            continue;
        AABB total = { glm::vec3(1e30f), glm::vec3(-1e30f) };
        for (const ModeloDoMovel& md : g_Modelos[t])
        {
            AABB c = CaixaDoModelo(md);
            total.min = glm::min(total.min, c.min);
            total.max = glm::max(total.max, c.max);
        }
        g_CaixaLocal[t] = total;
    }
    g_CaixaLocal[ESTATUA] = { glm::vec3(-0.12f, 0.0f, -0.12f), glm::vec3(0.12f, 0.30f, 0.12f) };
    g_CaixaLocal[CARRO]   = { glm::vec3(-1.00f, 0.0f, -2.08f), glm::vec3(1.00f, 1.45f, 2.08f) };

    // Medidas usadas pela luz e pela ação de dormir
    for (const ParteModelo& p : g_Modelos[LUMINARIA][0].partes)
        if (p.material == MAT_LAMPADA)
        {
            glm::vec3 bmin, bmax;
            GetVirtualObjectBBox(p.objeto.c_str(), bmin, bmax);
            g_AlturaLampada = 0.5f * (bmin.y + bmax.y);
        }
    for (const ParteModelo& p : g_Modelos[CAMA][0].partes)
        if (p.material == MAT_TECIDO)
        {
            glm::vec3 bmin, bmax;
            GetVirtualObjectBBox(p.objeto.c_str(), bmin, bmax);
            g_AlturaColchao = bmax.y;
        }
}

static void DesenharEstatua(const glm::mat4& M)
{
    // Ajusta o coelho para ter 0.3 m de altura, com a base em y = 0.
    glm::vec3 bmin, bmax;
    GetVirtualObjectBBox("the_bunny", bmin, bmax);
    float s = 0.3f / (bmax.y - bmin.y);
    glm::mat4 model = M
                    * Matrix_Scale(s, s, s)
                    * Matrix_Translate(-(bmin.x + bmax.x) / 2.0f, -bmin.y, -(bmin.z + bmax.z) / 2.0f);
    Cena_DesenharObjeto("the_bunny", model, MAT_ESTATUA);
}

static glm::mat4 MatrizDoMovel(const Movel& m)
{
    return Matrix_Translate(m.posicao.x, m.posicao.y, m.posicao.z) * Matrix_Rotate_Y(m.rotacao_y);
}

static void DesenharMovel(const Movel& m, bool destacado)
{
    glm::mat4 M = MatrizDoMovel(m);

    if (m.tipo == ESTATUA)
    {
        DesenharEstatua(M);
        return;
    }
    if (m.tipo == CARRO)
    {
        // Modelo hierárquico do carro (veja corrida.cpp)
        Corrida_DesenharCarro(M, COR_CARRO_JOGADOR, 0.0f, 0.0f, false);
        return;
    }

    // Se o móvel está destacado (modo decoração), o uniform "highlight" já
    // tem o verde/vermelho; nesse caso a cúpula apagada não o sobrescreve.
    for (const ModeloDoMovel& md : g_Modelos[m.tipo])
        for (const ParteModelo& p : md.partes)
        {
            bool cupula_apagada = (p.material == MAT_LAMPADA && m.desligado && !destacado);
            if (cupula_apagada)
                glUniform4f(g_highlight_uniform, 0.25f, 0.22f, 0.18f, 0.7f);
            Cena_DesenharObjeto(p.objeto.c_str(), M * md.deslocamento, p.material);
            if (cupula_apagada)
                glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
        }

    // Tela da TV: placa fina na frente do aparelho (Blinn-Phong; quando
    // ligada mostra uma imagem animada, veja MAT_TELA no shader)
    if (m.tipo == TELEVISAO)
    {
        glUniform1i(g_tv_on_uniform, m.tv_ligada ? 1 : 0);
        // A tela do modelo fica 1 cm atrás da moldura: a placa vai da tela
        // até um pouco à frente da moldura, cobrindo só a área da tela
        const AABB& c = g_CaixaTela;
        Caixa(M, MAT_TELA, glm::vec3(c.min.x, c.min.y, c.max.z),
                           glm::vec3(c.max.x, c.max.y, c.max.z + 0.012f));
    }
}

// ---------------------------------------------------------------------------
// Física das portas: a folha gira em torno da dobradiça e para ao encostar
// em um móvel.

static glm::vec3 DirecaoFolha(const Porta& p, float angulo)
{
    float a = p.rotacao_base + p.sentido * angulo; // mesma rotação do desenho
    return glm::vec3(std::cos(a), 0.0f, -std::sin(a));
}

// true se a folha da porta, aberta no ângulo dado, encosta na caixa "c".
// Teste no plano XZ: pontos ao longo da folha (e dos dois lados dela, pela
// espessura) contra a caixa do móvel.
static bool FolhaColideCaixa(const Porta& p, float angulo, const AABB& c)
{
    glm::vec3 dir = DirecaoFolha(p, angulo);
    glm::vec3 normal(-dir.z, 0.0f, dir.x);
    for (float t = 0.05f; t <= LARGURA_PORTA + 1e-3f; t += 0.05f)
        for (int lado = -1; lado <= 1; ++lado)
        {
            glm::vec3 q = p.dobradica + dir * t + normal * (0.03f * lado);
            if (Intersecao_PontoXZ_AABB(q.x, q.z, c))
                return true;
        }
    return false;
}

// Maior ângulo (de 0 até ANGULO_ABERTA) que a folha alcança sem encostar em
// nenhum móvel (ou só no móvel "so_este", se >= 0)
static float AnguloMaximo(const Porta& p, int so_este)
{
    // Só interessam os móveis ao alcance da folha
    std::vector<AABB> perto;
    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        const Movel& m = g_Moveis[i];
        if ((so_este >= 0 && (int)i != so_este) || Cena_EhEnfeite(m.tipo) || m.tipo == CARRO)
            continue;
        AABB c = Cena_AABBDoMovel(m);
        glm::vec3 q = glm::clamp(p.dobradica, c.min, c.max);
        if (glm::length(glm::vec2(q.x - p.dobradica.x, q.z - p.dobradica.z)) < LARGURA_PORTA + 0.05f)
            perto.push_back(c);
    }
    if (perto.empty())
        return ANGULO_ABERTA;

    const float passo = PI_PORTA / 180.0f; // 1 grau
    for (float a = 0.0f; a <= ANGULO_ABERTA; a += passo)
        for (const AABB& c : perto)
            if (FolhaColideCaixa(p, a, c))
                return std::max(0.0f, a - passo);
    return ANGULO_ABERTA;
}

void Cena_AtualizarPortas()
{
    for (Porta& p : g_Portas)
    {
        p.angulo_max = AnguloMaximo(p, -1);
        p.angulo = std::min(p.angulo, p.angulo_max);
    }
}

int   Cena_NumPortas()                 { return (int)g_Portas.size(); }
float Cena_AnguloPorta(int i)          { return g_Portas[i].angulo; }
float Cena_AnguloMaximoPorta(int i)    { return g_Portas[i].angulo_max; }
bool  Cena_PortaTravada(int i)         { return g_Portas[i].angulo_max < ANGULO_PASSAGEM; }

// Vão da porta (fechada), com a espessura da parede. Quando a porta está
// travada, essa caixa é um obstáculo como as paredes.
static AABB VaoDaPorta(const Porta& p, float profundidade)
{
    glm::vec3 centro = p.dobradica + DirecaoFolha(p, 0.0f) * (LARGURA_PORTA / 2.0f);
    glm::vec3 meio(LARGURA_PORTA / 2.0f, 0.0f, LARGURA_PORTA / 2.0f);
    meio[p.eixo_parede] = profundidade;
    return { centro - meio, centro + meio + glm::vec3(0.0f, ALTURA_PORTA, 0.0f) };
}

bool Cena_MovelBloqueiaPorta(int indice)
{
    const Movel& m = g_Moveis[indice];
    if (Cena_EhEnfeite(m.tipo) || m.tipo == CARRO)
        return false;
    AABB a = Cena_AABBDoMovel(m);
    for (const Porta& p : g_Portas)
    {
        // Na passagem (dos dois lados do vão) ou no caminho da folha
        if (Intersecao_AABB_AABB(a, VaoDaPorta(p, 0.6f)))
            return true;
        if (AnguloMaximo(p, indice) < ANGULO_PASSAGEM)
            return true;
    }
    return false;
}

void Cena_AjustarEnfeites()
{
    for (size_t i = 0; i < g_Moveis.size(); ++i)
        if (Cena_EhEnfeite(g_Moveis[i].tipo))
            g_Moveis[i].posicao.y = Cena_AlturaApoio(g_Moveis[i].posicao.x, g_Moveis[i].posicao.z, (int)i);
}

int Cena_Comodo(glm::vec3 p)
{
    if (p.x < -6.0f || p.x > 6.0f || p.z < -4.0f || p.z > 4.0f)
        return 0; // fora (inclui a face externa das paredes)
    if (p.x < 1.0f)
        return 1; // sala + cozinha
    return (p.z < 1.0f) ? 2 : 3; // quarto ou banheiro
}

// ---------------------------------------------------------------------------

void Cena_Inicializar()
{
    ConstruirCasa();
    ConstruirJardim();
    PrepararModelos();
    g_TempoCena = 0.0f;

    g_Moveis.clear();

    // Sala de jantar: mesa com três cadeiras (instâncias do mesmo modelo)
    g_Moveis.push_back({MESA,    glm::vec3(-3.5f,  0.0f, 2.0f),  0.0f});
    g_Moveis.push_back({CADEIRA, glm::vec3(-3.5f,  0.0f, 1.3f),  0.0f});
    g_Moveis.push_back({CADEIRA, glm::vec3(-3.5f,  0.0f, 2.7f),  PI});
    g_Moveis.push_back({CADEIRA, glm::vec3(-4.6f,  0.0f, 2.0f),  PI / 2.0f});

    // Em cima da mesa: estátua (coelho) e vaso de planta
    float tampo = g_CaixaLocal[MESA].max.y;
    g_Moveis.push_back({ESTATUA,     glm::vec3(-3.85f, tampo, 2.0f), 0.4f});
    g_Moveis.push_back({VASO_PLANTA, glm::vec3(-3.10f, tampo, 2.0f), 0.0f});

    // Sala de estar: sofá de frente para a TV
    g_Moveis.push_back({SOFA,      glm::vec3(-3.0f, 0.0f, -3.5f), 0.0f});
    g_Moveis.push_back({TELEVISAO, glm::vec3(-3.0f, 0.0f, -1.3f), PI});
    g_Moveis.push_back({LUMINARIA, glm::vec3(-5.5f, 0.0f, -3.6f), 0.0f});

    // Cozinha
    g_Moveis.push_back({BALCAO,    glm::vec3(-0.95f, 0.0f, -3.5f),  0.0f});
    g_Moveis.push_back({GELADEIRA, glm::vec3( 0.42f, 0.0f, -3.65f), 0.0f});

    // Quarto
    g_Moveis.push_back({CAMA, glm::vec3(4.5f, 0.0f, -2.82f), 0.0f});

    // Banheiro
    g_Moveis.push_back({VASO_SANITARIO, glm::vec3(5.45f, 0.0f, 3.0f),  -PI / 2.0f});
    g_Moveis.push_back({PIA,            glm::vec3(3.0f,  0.0f, 3.65f), PI});

    // Carro estacionado na rua, na faixa perto da calçada, de frente para +x.
    // A porta do motorista (lado +x do modelo) fica virada para a casa.
    g_Moveis.push_back({CARRO, glm::vec3(-6.5f, 0.0f, 13.1f), PI / 2.0f});

    Cena_AtualizarPortas();

    // Aviso (no terminal) se algum móvel começar em posição inválida (o
    // carro fica fora da casa de propósito)
    for (size_t i = 0; i < g_Moveis.size(); ++i)
        if (g_Moveis[i].tipo != CARRO && !Cena_PosicaoValida((int)i))
        {
            AABB c = Cena_AABBDoMovel(g_Moveis[i]);
            fprintf(stderr, "AVISO: movel %d (tipo %d) comeca em posicao invalida: x [%.2f, %.2f] y [%.2f, %.2f] z [%.2f, %.2f]\n",
                    (int)i, (int)g_Moveis[i].tipo, c.min.x, c.max.x, c.min.y, c.max.y, c.min.z, c.max.z);
        }
}

void Cena_Atualizar(float dt, glm::vec3 posicao_personagem)
{
    g_TempoCena += dt;
    Cena_AtualizarPortas();

    for (Porta& p : g_Portas)
    {
        // Centro do vão da porta (fechada)
        glm::vec3 dir(std::cos(p.rotacao_base), 0.0f, -std::sin(p.rotacao_base));
        glm::vec3 centro = p.dobradica + dir * (LARGURA_PORTA / 2.0f);
        glm::vec3 d = posicao_personagem - centro;
        d.y = 0.0f;

        // Abre se o personagem está perto; a velocidade depende de dt. A
        // folha não passa do ponto em que encosta em um móvel.
        float alvo = (glm::length(d) < 1.4f) ? p.angulo_max : 0.0f;
        p.angulo += (alvo - p.angulo) * std::min(1.0f, 4.0f * dt);
        p.angulo = std::min(p.angulo, p.angulo_max);
    }
}

std::vector<glm::vec3> Cena_LuzesLampadas()
{
    std::vector<glm::vec3> luzes;
    for (const Movel& m : g_Moveis)
        if (m.tipo == LUMINARIA && !m.desligado && (int)luzes.size() < MAX_LAMPADAS)
        {
            glm::vec4 p = MatrizDoMovel(m) * glm::vec4(0.0f, g_AlturaLampada, 0.0f, 1.0f);
            luzes.push_back(glm::vec3(p.x, p.y, p.z));
        }
    return luzes;
}

// ---------------------------------------------------------------------------
// Ciclo do dia: a posição e a cor do sol, a luz ambiente e o céu dependem da
// hora do relógio do jogo (que avança com delta t, veja necessidades.cpp).

static float HoraDoDia()
{
    return Relogio_Hora() + Relogio_Minuto() / 60.0f;
}

// Elevação do sol: -1 (meia-noite) a 1 (meio-dia); > 0 entre 6h e 18h
static float ElevacaoSol()
{
    return std::sin((HoraDoDia() - 6.0f) / 12.0f * PI);
}

static float Suave(float a, float b, float x)
{
    float t = std::max(0.0f, std::min(1.0f, (x - a) / (b - a)));
    return t * t * (3.0f - 2.0f * t);
}

glm::vec3 Cena_CorCeu()
{
    float e = ElevacaoSol();
    glm::vec3 noite(0.02f, 0.03f, 0.08f);
    glm::vec3 dia(0.55f, 0.75f, 0.95f);
    glm::vec3 por_do_sol(0.95f, 0.55f, 0.35f);

    glm::vec3 cor = glm::mix(noite, dia, Suave(-0.15f, 0.35f, e));
    float laranja = std::max(0.0f, 1.0f - std::fabs(e) / 0.25f); // perto do horizonte
    return glm::mix(cor, por_do_sol, 0.6f * laranja);
}

static void EnviarIluminacao()
{
    float e = ElevacaoSol();
    float a = (HoraDoDia() - 6.0f) / 12.0f * PI; // 0 ao nascer, pi ao pôr do sol

    glm::vec3 direcao, cor;
    if (e > -0.05f)
    {
        // Sol: nasce a leste (+x) e se põe a oeste (-x)
        direcao = glm::vec3(std::cos(a), std::max(e, 0.05f), -0.45f);
        glm::vec3 branco(1.0f, 0.95f, 0.85f), laranja(1.0f, 0.55f, 0.30f);
        cor = glm::mix(laranja, branco, Suave(0.0f, 0.4f, e)) * Suave(-0.05f, 0.12f, e);
    }
    else
    {
        // Lua: luz fraca e azulada
        direcao = glm::vec3(0.3f, 1.0f, 0.4f);
        cor = glm::vec3(0.10f, 0.12f, 0.22f);
    }

    glm::vec3 ambiente = glm::mix(glm::vec3(0.06f, 0.07f, 0.12f), glm::vec3(0.22f, 0.24f, 0.28f), Suave(-0.15f, 0.3f, e));

    // As lâmpadas brilham mais à noite (quando faz mais diferença). Todas
    // têm a mesma cor; cada luminária acesa é uma luz pontual.
    glm::vec3 lampada = glm::vec3(1.0f, 0.75f, 0.45f) * (e > 0.0f ? 1.0f : 2.2f);

    std::vector<glm::vec3> luzes = Cena_LuzesLampadas();
    glm::vec4 posicoes[MAX_LAMPADAS];
    for (size_t i = 0; i < luzes.size(); ++i)
        posicoes[i] = glm::vec4(luzes[i], 1.0f);

    glUniform4f(g_sun_direction_uniform, direcao.x, direcao.y, direcao.z, 0.0f);
    glUniform3f(g_sun_color_uniform, cor.x, cor.y, cor.z);
    glUniform3f(g_ambient_color_uniform, ambiente.x, ambiente.y, ambiente.z);
    glUniform1i(g_lamp_count_uniform, (GLint)luzes.size());
    if (!luzes.empty())
        glUniform4fv(g_lamp_position_uniform, (GLsizei)luzes.size(), glm::value_ptr(posicoes[0]));
    glUniform3f(g_lamp_color_uniform, lampada.x, lampada.y, lampada.z);
    glUniform1f(g_time_uniform, g_TempoCena);
    glm::vec3 ceu = Cena_CorCeu();
    glUniform3f(g_fog_color_uniform, ceu.r, ceu.g, ceu.b);
    glUniform1i(g_tv_on_uniform, 0); // cada TV envia o seu estado (DesenharMovel)
}

void Cena_Desenhar()
{
    EnviarIluminacao();

    DesenharCasa();
    DesenharPortas();
    DesenharPlantas();

    // Sombras de contato embaixo das plantas e dos móveis que ficam no chão
    for (const Planta& p : g_Plantas)
        Cena_DesenharSombra(p.posicao.x, p.posicao.z, 0.22f * p.altura, 0.22f * p.altura);
    for (const Movel& m : g_Moveis)
    {
        if (m.posicao.y > 0.01f || Cena_EhEnfeite(m.tipo))
            continue;
        AABB c = Cena_AABBDoMovel(m);
        glm::vec3 centro = (c.min + c.max) * 0.5f;
        glm::vec3 tam    = c.max - c.min;
        Cena_DesenharSombra(centro.x, centro.z, 0.62f * tam.x + 0.08f, 0.62f * tam.z + 0.08f);
    }

    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        // Destaque do móvel selecionado no modo decoração
        if ((int)i == g_MovelDestacado)
        {
            if (g_DestaqueValido) glUniform4f(g_highlight_uniform, 0.2f, 1.0f, 0.3f, 0.35f);
            else                  glUniform4f(g_highlight_uniform, 1.0f, 0.15f, 0.1f, 0.5f);
        }
        DesenharMovel(g_Moveis[i], (int)i == g_MovelDestacado);
        glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
    }
}

// ---------------------------------------------------------------------------
// Interação: onde o personagem fica para usar cada móvel (coordenadas locais
// do móvel; a frente do móvel é +z). "rotacao" é relativa ao móvel: 0 = o
// personagem olha para +z, pi = olha para o móvel (-z).

InfoInteracao Cena_InfoInteracao(int indice)
{
    // Os pontos são calculados a partir da caixa do modelo 3D: o personagem
    // para um pouco à frente do móvel; para sentar ou deitar, a pose fica
    // sobre o assento ou o colchão.
    const Movel& m = g_Moveis[indice];
    const AABB&  c = g_CaixaLocal[m.tipo];
    float frente = c.max.z;
    float fundo  = c.min.z;

    glm::vec3 aprox(0.0f, 0.0f, frente + 0.45f);
    glm::vec3 pose = aprox;
    float rot = PI; // olhando para o móvel

    switch (m.tipo)
    {
        // Sentar: pose.y é a altura do assento (medida nos modelos 3D); o
        // personagem apoia o quadril sobre ela (veja Personagem_Desenhar)
        case CADEIRA:
            pose = glm::vec3(0.0f, 0.48f, fundo + 0.5f * (frente - fundo)); rot = 0.0f; break;
        case SOFA:
            // O assento do sofá é fundo (vai até a frente do modelo): se a
            // bacia ficasse no meio dele, as canelas (que descem ~0.28 m à
            // frente da bacia na animação) atravessariam o estofado. A bacia
            // fica então a 0.25 m da borda da frente, com as pernas para fora.
            pose = glm::vec3(0.0f, 0.46f, frente - 0.25f); rot = 0.0f; break;
        case VASO_SANITARIO:
            pose = glm::vec3(0.0f, 0.46f, fundo + 0.6f * (frente - fundo)); rot = 0.0f; break;
        case CAMA: // deitado de costas, pés perto do pé da cama
            pose = glm::vec3(0.0f, g_AlturaColchao, frente - 0.3f); rot = 0.0f; break;
        case CARRO: // em pé, ao lado da porta do motorista
            aprox = pose = glm::vec3(1.35f, 0.0f, 0.3f); rot = -PI / 2.0f; break;
        default: break;
    }

    glm::mat4 M = MatrizDoMovel(m);
    InfoInteracao info;
    info.aproximacao = glm::vec3(M * glm::vec4(aprox, 1.0f));
    info.pose        = glm::vec3(M * glm::vec4(pose, 1.0f));
    info.aproximacao.y = 0.0f;
    info.rotacao     = m.rotacao_y + rot;
    return info;
}

// ---------------------------------------------------------------------------
// Colisão

// Caixa de cada tipo de móvel em coordenadas locais (calculada a partir dos
// modelos 3D em PrepararModelos()).
static AABB AABBLocal(TipoMovel tipo)
{
    return g_CaixaLocal[tipo];
}

AABB Cena_AABBDoMovel(const Movel& m)
{
    // Transformamos os 8 cantos da caixa local e pegamos a caixa alinhada aos
    // eixos que contém todos eles (funciona para qualquer ângulo de rotação).
    AABB local = AABBLocal(m.tipo);
    glm::mat4 M = MatrizDoMovel(m);
    AABB res = { glm::vec3(1e30f), glm::vec3(-1e30f) };
    for (int i = 0; i < 8; ++i)
    {
        glm::vec4 c((i & 1) ? local.max.x : local.min.x,
                    (i & 2) ? local.max.y : local.min.y,
                    (i & 4) ? local.max.z : local.min.z, 1.0f);
        glm::vec4 w = M * c;
        res.min = glm::min(res.min, glm::vec3(w));
        res.max = glm::max(res.max, glm::vec3(w));
    }
    return res;
}

bool Cena_EsferaColide(glm::vec3 centro, float raio, int ignorar)
{
    for (const PecaCasa& p : g_PecasCasa)
        if (p.solida && Intersecao_Esfera_AABB(centro, raio, p.caixa))
            return true;

    for (int i = 0; i < (int)g_Portas.size(); ++i)
        if (Cena_PortaTravada(i) && Intersecao_Esfera_AABB(centro, raio, VaoDaPorta(g_Portas[i], 0.1f)))
            return true;

    for (const Planta& p : g_Plantas)
    {
        AABB base = { p.posicao - glm::vec3(p.raio_colisao, 0.0f, p.raio_colisao),
                      p.posicao + glm::vec3(p.raio_colisao, p.altura, p.raio_colisao) };
        if (Intersecao_Esfera_AABB(centro, raio, base))
            return true;
    }

    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        if ((int)i == ignorar || Cena_EhEnfeite(g_Moveis[i].tipo))
            continue;
        if (Intersecao_Esfera_AABB(centro, raio, Cena_AABBDoMovel(g_Moveis[i])))
            return true;
    }
    return false;
}

bool Cena_PosicaoValida(int indice)
{
    const Movel& m = g_Moveis[indice];

    // Encolhemos um pouco a caixa, para que encostar em algo seja permitido.
    AABB a = Cena_AABBDoMovel(m);
    a.min += glm::vec3(0.01f);
    a.max -= glm::vec3(0.01f);

    // Enfeites ficam apoiados em cima de outros móveis (ou no chão): só
    // precisam estar dentro da casa e fora das paredes
    if (Cena_EhEnfeite(m.tipo))
    {
        if (a.min.x < AREA_INTERNA.min.x || a.max.x > AREA_INTERNA.max.x ||
            a.min.z < AREA_INTERNA.min.z || a.max.z > AREA_INTERNA.max.z)
            return false;
        for (const PecaCasa& p : g_PecasCasa)
            if (p.solida && Intersecao_AABB_AABB(a, p.caixa))
                return false;
        return true;
    }

    // Precisa estar dentro da casa
    if (a.min.x < AREA_INTERNA.min.x || a.max.x > AREA_INTERNA.max.x ||
        a.min.z < AREA_INTERNA.min.z || a.max.z > AREA_INTERNA.max.z)
        return false;

    for (const PecaCasa& p : g_PecasCasa)
        if (p.solida && Intersecao_AABB_AABB(a, p.caixa))
            return false;

    // O vão da porta em si (entre os batentes) não pode ser ocupado. Na
    // frente da porta pode: a porta então não abre (veja AnguloMaximo).
    for (const Porta& p : g_Portas)
        if (Intersecao_AABB_AABB(a, VaoDaPorta(p, 0.1f)))
            return false;

    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        if ((int)i == indice || Cena_EhEnfeite(g_Moveis[i].tipo))
            continue;
        if (Intersecao_AABB_AABB(a, Cena_AABBDoMovel(g_Moveis[i])))
            return false;
    }

    // Móveis usados pelo personagem: o ponto onde ele fica para usar o
    // móvel precisa estar dentro da casa e longe das paredes. Senão (ex:
    // geladeira virada para a parede) o personagem teria que usá-lo através
    // da parede, ou de fora da casa.
    if (m.tipo != MESA && m.tipo != CARRO)
    {
        glm::vec3 p = Cena_InfoInteracao(indice).aproximacao;
        const float raio = 0.2f; // um pouco menor que o do personagem (0.25)
        if (p.x - raio < AREA_INTERNA.min.x || p.x + raio > AREA_INTERNA.max.x ||
            p.z - raio < AREA_INTERNA.min.z || p.z + raio > AREA_INTERNA.max.z)
            return false;
        for (const PecaCasa& pc : g_PecasCasa)
            if (pc.solida && Intersecao_Esfera_AABB(glm::vec3(p.x, 0.5f, p.z), raio, pc.caixa))
                return false;
    }
    return true;
}

float Cena_AlturaApoio(float x, float z, int ignorar)
{
    float altura = 0.0f;
    for (size_t i = 0; i < g_Moveis.size(); ++i)
    {
        if ((int)i == ignorar || Cena_EhEnfeite(g_Moveis[i].tipo) || g_Moveis[i].tipo == LUMINARIA)
            continue;
        AABB c = Cena_AABBDoMovel(g_Moveis[i]);
        if (Intersecao_PontoXZ_AABB(x, z, c))
            altura = std::max(altura, c.max.y);
    }
    return altura;
}

int Cena_MovelAtingido(const Raio& r)
{
    int   melhor   = -1;
    float melhor_t = 1e30f;
    float t;

    for (size_t i = 0; i < g_Moveis.size(); ++i)
        if (Intersecao_Raio_AABB(r, Cena_AABBDoMovel(g_Moveis[i]), t) && t < melhor_t)
        {
            melhor   = (int)i;
            melhor_t = t;
        }

    // Uma parede mais próxima da câmera "esconde" o móvel (paredes
    // recortadas usam a altura que aparece na tela)
    AABB caixa;
    for (const PecaCasa& p : g_PecasCasa)
        if (p.solida && CaixaVisivel(p, caixa) && Intersecao_Raio_AABB(r, caixa, t) && t < melhor_t)
            return -1;

    return melhor;
}

float Cena_DistanciaAteParede(const Raio& r, float max_dist)
{
    float melhor = max_dist;
    float t;
    for (const PecaCasa& p : g_PecasCasa)
        if (p.solida && Intersecao_Raio_AABB(r, p.caixa, t) && t < melhor)
            melhor = t;
    for (int i = 0; i < (int)g_Portas.size(); ++i)
        if (Cena_PortaTravada(i) && Intersecao_Raio_AABB(r, VaoDaPorta(g_Portas[i], 0.1f), t) && t < melhor)
            melhor = t;
    return melhor;
}
