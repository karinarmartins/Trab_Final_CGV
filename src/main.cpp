//     Universidade Federal do Rio Grande do Sul
//             Instituto de Informática
//       Departamento de Informática Aplicada
//
//    INF01047 Computação Gráfica e Visualização I
//               Prof. Eduardo Gastal
//
//     CÓDIGO BASE PARA O TRABALHO FINAL
//

// Arquivos "headers" padrões de C podem ser incluídos em um
// programa C++, sendo necessário somente adicionar o caractere
// "c" antes de seu nome, e remover o sufixo ".h". Exemplo:
//    #include <stdio.h> // Em C
//  vira
//    #include <cstdio> // Em C++
//
#include <cmath>
#include <cstdio>
#include <cstdlib>

// Headers abaixo são específicos de C++
#include <set>
#include <map>
#include <stack>
#include <string>
#include <cstring>
#include <vector>
#include <limits>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <algorithm>

// Headers das bibliotecas OpenGL
#include <glad/glad.h>   // Criação de contexto OpenGL 3.3
#include <GLFW/glfw3.h>  // Criação de janelas do sistema operacional

// Headers da biblioteca GLM: criação de matrizes e vetores.
#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/glm.hpp>

// Headers da biblioteca para carregar modelos obj
#include <tiny_obj_loader.h>

#include <stb_image.h>

// Headers locais, definidos na pasta "include/"
#include "utils.h"
#include "matrices.h"
#include "cena.h"
#include "camera.h"
#include "personagem.h"
#include "esqueleto.h"
#include "decoracao.h"
#include "collisions.h"
#include "menu.h"
#include "necessidades.h"
#include "ui.h"
#include "corrida.h"
#include "ambiente.h"
#include "loja.h"
#include "missoes.h"
#include "sombras.h"
#include "salvamento.h"

// Estrutura que representa um modelo geométrico carregado a partir de um
// arquivo ".obj". Veja https://en.wikipedia.org/wiki/Wavefront_.obj_file .
struct ObjModel
{
    tinyobj::attrib_t                 attrib;
    std::vector<tinyobj::shape_t>     shapes;
    std::vector<tinyobj::material_t>  materials;

    // Este construtor lê o modelo de um arquivo utilizando a biblioteca tinyobjloader.
    // Veja: https://github.com/syoyo/tinyobjloader
    ObjModel(const char* filename, const char* basepath = NULL, bool triangulate = true)
    {
        printf("Carregando objetos do arquivo \"%s\"...\n", filename);

        // Se basepath == NULL, então setamos basepath como o dirname do
        // filename, para que os arquivos MTL sejam corretamente carregados caso
        // estejam no mesmo diretório dos arquivos OBJ.
        std::string fullpath(filename);
        std::string dirname;
        if (basepath == NULL)
        {
            auto i = fullpath.find_last_of("/");
            if (i != std::string::npos)
            {
                dirname = fullpath.substr(0, i+1);
                basepath = dirname.c_str();
            }
        }

        std::string warn;
        std::string err;
        bool ret = tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err, filename, basepath, triangulate);

        if (!err.empty())
            fprintf(stderr, "\n%s\n", err.c_str());

        if (!ret)
            throw std::runtime_error("Erro ao carregar modelo.");

        for (size_t shape = 0; shape < shapes.size(); ++shape)
        {
            if (shapes[shape].name.empty())
            {
                fprintf(stderr,
                        "*********************************************\n"
                        "Erro: Objeto sem nome dentro do arquivo '%s'.\n"
                        "Veja https://www.inf.ufrgs.br/~eslgastal/fcg-faq-etc.html#Modelos-3D-no-formato-OBJ .\n"
                        "*********************************************\n",
                    filename);
                throw std::runtime_error("Objeto sem nome.");
            }
            printf("- Objeto '%s'\n", shapes[shape].name.c_str());
        }

        printf("OK.\n");
    }
};


// Declaração de funções utilizadas para pilha de matrizes de modelagem.
void PushMatrix(glm::mat4 M);
void PopMatrix(glm::mat4& M);

// Declaração de várias funções utilizadas em main().  Essas estão definidas
// logo após a definição de main() neste arquivo.
void BuildTrianglesAndAddToVirtualScene(ObjModel*); // Constrói representação de um ObjModel como malha de triângulos para renderização
void ComputeNormals(ObjModel* model); // Computa normais de um ObjModel, caso não existam.
void LoadShadersFromFiles(); // Carrega os shaders de vértice e fragmento, criando um programa de GPU
void DesenharCeu(const glm::mat4& view, const glm::mat4& projection); // Domo do céu da casa
void LoadTextureImage(const char* filename); // Função que carrega imagens de textura
void LoadTextureArray(const std::vector<std::string>& arquivos); // Várias imagens em um GL_TEXTURE_2D_ARRAY
void DrawVirtualObject(const char* object_name); // Desenha um objeto armazenado em g_VirtualScene
GLuint LoadShader_Vertex(const char* filename);   // Carrega um vertex shader
GLuint LoadShader_Fragment(const char* filename); // Carrega um fragment shader
void LoadShader(const char* filename, GLuint shader_id); // Função utilizada pelas duas acima
GLuint CreateGpuProgram(GLuint vertex_shader_id, GLuint fragment_shader_id); // Cria um programa de GPU
void PrintObjModelInfo(ObjModel*); // Função para debugging

// Declaração de funções auxiliares para renderizar texto dentro da janela
// OpenGL. Estas funções estão definidas no arquivo "textrendering.cpp".
void TextRendering_Init();
float TextRendering_LineHeight(GLFWwindow* window);
float TextRendering_CharWidth(GLFWwindow* window);
void TextRendering_PrintString(GLFWwindow* window, const std::string &str, float x, float y, float scale = 1.0f);
void TextRendering_PrintMatrix(GLFWwindow* window, glm::mat4 M, float x, float y, float scale = 1.0f);
void TextRendering_PrintVector(GLFWwindow* window, glm::vec4 v, float x, float y, float scale = 1.0f);
void TextRendering_PrintMatrixVectorProduct(GLFWwindow* window, glm::mat4 M, glm::vec4 v, float x, float y, float scale = 1.0f);
void TextRendering_PrintMatrixVectorProductMoreDigits(GLFWwindow* window, glm::mat4 M, glm::vec4 v, float x, float y, float scale = 1.0f);
void TextRendering_PrintMatrixVectorProductDivW(GLFWwindow* window, glm::mat4 M, glm::vec4 v, float x, float y, float scale = 1.0f);

// Funções abaixo renderizam como texto na janela OpenGL algumas matrizes e
// outras informações do programa. Definidas após main().
void TextRendering_ShowModelViewProjection(GLFWwindow* window, glm::mat4 projection, glm::mat4 view, glm::mat4 model, glm::vec4 p_model);
void TextRendering_ShowProjection(GLFWwindow* window);
void TextRendering_ShowFramesPerSecond(GLFWwindow* window);
void TextRendering_ShowHUD(GLFWwindow* window);

// Funções callback para comunicação com o sistema operacional e interação do
// usuário. Veja mais comentários nas definições das mesmas, abaixo.
void FramebufferSizeCallback(GLFWwindow* window, int width, int height);
void ErrorCallback(int error, const char* description);
void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mode);
void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
void CursorPosCallback(GLFWwindow* window, double xpos, double ypos);
void ScrollCallback(GLFWwindow* window, double xoffset, double yoffset);
Raio RaioDoCursor(GLFWwindow* window);
void CursorNDC(GLFWwindow* window, float& x, float& y);

// Definimos uma estrutura que armazenará dados necessários para renderizar
// cada objeto da cena virtual.
struct SceneObject
{
    std::string  name;        // Nome do objeto
    size_t       first_index; // Índice do primeiro vértice dentro do vetor indices[] definido em BuildTrianglesAndAddToVirtualScene()
    size_t       num_indices; // Número de índices do objeto dentro do vetor indices[] definido em BuildTrianglesAndAddToVirtualScene()
    GLenum       rendering_mode; // Modo de rasterização (GL_TRIANGLES, GL_TRIANGLE_STRIP, etc.)
    GLuint       vertex_array_object_id; // ID do VAO onde estão armazenados os atributos do modelo
    glm::vec3    bbox_min; // Axis-Aligned Bounding Box do objeto
    glm::vec3    bbox_max;
};

// Abaixo definimos variáveis globais utilizadas em várias funções do código.

// A cena virtual é uma lista de objetos nomeados, guardados em um dicionário
// (map).  Veja dentro da função BuildTrianglesAndAddToVirtualScene() como que são incluídos
// objetos dentro da variável g_VirtualScene, e veja na função main() como
// estes são acessados.
std::map<std::string, SceneObject> g_VirtualScene;

// Pilha que guardará as matrizes de modelagem.
std::stack<glm::mat4>  g_MatrixStack;

// Razão de proporção da janela (largura/altura). Veja função FramebufferSizeCallback().
float g_ScreenRatio = 1.0f;

// "g_LeftMouseButtonPressed = true" se o usuário está com o botão esquerdo do mouse
// pressionado no momento atual. Veja função MouseButtonCallback().
bool g_LeftMouseButtonPressed = false;
bool g_RightMouseButtonPressed = false; // Análogo para botão direito do mouse
bool g_MiddleMouseButtonPressed = false; // Análogo para botão do meio do mouse

// Matrizes da câmera do quadro atual. Guardadas para calcular o raio do
// mouse (mouse picking) dentro dos callbacks.
glm::mat4 g_MatrizView;
glm::mat4 g_MatrizProjection;

// Variável que controla o tipo de projeção utilizada: perspectiva ou ortográfica.
bool g_UsePerspectiveProjection = true;

// Variável que controla se o texto informativo será mostrado na tela.
bool g_ShowInfoText = true;

// Variáveis que definem um programa de GPU (shaders). Veja função LoadShadersFromFiles().
GLuint g_GpuProgramID = 0;
GLint g_model_uniform;
GLint g_view_uniform;
GLint g_projection_uniform;
GLint g_object_id_uniform;
GLint g_bbox_min_uniform;
GLint g_bbox_max_uniform;
GLint g_object_scale_uniform;
GLint g_sun_direction_uniform;
GLint g_lamp_position_uniform;
GLint g_highlight_uniform;
GLint g_sun_color_uniform;
GLint g_ambient_color_uniform;
GLint g_lamp_color_uniform;
GLint g_lamp_count_uniform;
GLint g_time_uniform;
GLint g_tv_on_uniform;
GLint g_fog_color_uniform;
GLint g_base_color_uniform;
GLint g_fog_uniform;
GLint g_farol_count_uniform;
GLint g_farol_pos_uniform;
GLint g_farol_dir_uniform;
GLint g_farol_color_uniform;

// Nome, no shader principal, da textura de cada unidade (0, 1, 2...), na
// ordem em que são carregadas em main(). Os nomes "TextureImage<n>" são os
// de antes de as texturas da casa irem para o array "TexturasCasa".
static const char* NOMES_TEXTURAS[] = {
    "TexturasCasa",
    "TextureImage6", "TextureImage7", "TextureImage8", "TextureImage10",
    "TextureImage11", "TextureImage12", "TextureImage13", "TextureImage14",
    "TexturasCorrida",
};
static const int NUM_TEXTURAS_PRINCIPAIS = sizeof(NOMES_TEXTURAS) / sizeof(NOMES_TEXTURAS[0]);
static const int UNIDADE_CEU    = NUM_TEXTURAS_PRINCIPAIS;     // usada só pelo programa do céu
static const int UNIDADE_SOMBRA = NUM_TEXTURAS_PRINCIPAIS + 1; // shadow map (veja sombras.cpp)

// Programa de GPU do céu (shader_ceu_vertex.glsl e shader_ceu_fragment.glsl)
GLuint g_CeuProgramID = 0;
GLint  g_ceu_view_uniform, g_ceu_projection_uniform, g_ceu_pesos_uniform,
       g_ceu_giros_uniform, g_ceu_horizonte_uniform;

// Número de texturas carregadas pela função LoadTextureImage()
GLuint g_NumLoadedTextures = 0;

int main(int argc, char* argv[])
{
    // Inicializamos a biblioteca GLFW, utilizada para criar uma janela do
    // sistema operacional, onde poderemos renderizar com OpenGL.
    int success = glfwInit();
    if (!success)
    {
        fprintf(stderr, "ERROR: glfwInit() failed.\n");
        std::exit(EXIT_FAILURE);
    }

    // Definimos o callback para impressão de erros da GLFW no terminal
    glfwSetErrorCallback(ErrorCallback);

    // Pedimos para utilizar OpenGL versão 3.3 (ou superior)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);

    #ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    #endif

    // Pedimos para utilizar o perfil "core", isto é, utilizaremos somente as
    // funções modernas de OpenGL.
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    // Antisserrilhado (MSAA): 4 amostras por pixel suavizam as bordas
    glfwWindowHint(GLFW_SAMPLES, 4);

    // Criamos uma janela do sistema operacional, com 800 colunas e 600 linhas
    // de pixels, e com título "INF01047 ...".
    GLFWwindow* window;
    window = glfwCreateWindow(1280, 720, "The Simsmulator - INF01047 - 00590451 Karina Ribeiro Martins / 00595092 Antonio Augusto Specht", NULL, NULL);
    if (!window)
    {
        glfwTerminate();
        fprintf(stderr, "ERROR: glfwCreateWindow() failed.\n");
        std::exit(EXIT_FAILURE);
    }

    // Definimos a função de callback que será chamada sempre que o usuário
    // pressionar alguma tecla do teclado ...
    glfwSetKeyCallback(window, KeyCallback);
    // ... ou clicar os botões do mouse ...
    glfwSetMouseButtonCallback(window, MouseButtonCallback);
    // ... ou movimentar o cursor do mouse em cima da janela ...
    glfwSetCursorPosCallback(window, CursorPosCallback);
    // ... ou rolar a "rodinha" do mouse.
    glfwSetScrollCallback(window, ScrollCallback);

    // Indicamos que as chamadas OpenGL deverão renderizar nesta janela
    glfwMakeContextCurrent(window);

    // Carregamento de todas funções definidas por OpenGL 3.3, utilizando a
    // biblioteca GLAD.
    gladLoadGLLoader((GLADloadproc) glfwGetProcAddress);

    // Definimos a função de callback que será chamada sempre que a janela for
    // redimensionada, por consequência alterando o tamanho do "framebuffer"
    // (região de memória onde são armazenados os pixels da imagem).
    glfwSetFramebufferSizeCallback(window, FramebufferSizeCallback);
    FramebufferSizeCallback(window, 1280, 720); // Forçamos a chamada do callback acima, para definir g_ScreenRatio.

    // Imprimimos no terminal informações sobre a GPU do sistema
    const GLubyte *vendor      = glGetString(GL_VENDOR);
    const GLubyte *renderer    = glGetString(GL_RENDERER);
    const GLubyte *glversion   = glGetString(GL_VERSION);
    const GLubyte *glslversion = glGetString(GL_SHADING_LANGUAGE_VERSION);

    printf("GPU: %s, %s, OpenGL %s, GLSL %s\n", vendor, renderer, glversion, glslversion);

    // Carregamos os shaders de vértices e de fragmentos que serão utilizados
    // para renderização. Veja slides 180-200 do documento Aula_03_Rendering_Pipeline_Grafico.pdf.
    //
    LoadShadersFromFiles();

    // Carregamos as imagens de textura. A ORDEM importa: cada imagem vai para
    // a próxima unidade de textura livre, na ordem de NOMES_TEXTURAS (veja
    // LoadShadersFromFiles).
    //
    // Unidade 0: as texturas pequenas (128x128) que se repetem pela casa,
    // juntas em um texture array ("TexturasCasa" no shader). A ordem define
    // a camada (CASA_* em shader_fragment.glsl).
    LoadTextureArray({
        "../../data/textures/default_wood.png",             // 0: piso de madeira
        "../../data/textures/default_stone_block.png",      // 1: piso do banheiro
        "../../data/textures/default_silver_sandstone.png", // 2: parede interna
        "../../data/textures/default_brick.png",            // 3: tijolo
        "../../data/textures/default_junglewood.png",       // 4: madeira dos móveis
        "../../data/textures/wool_red.png",                 // 5: tecido vermelho
        "../../data/textures/wool_white.png",               // 6: tecido branco
    });
    // Unidades 1 a 8: imagens de tamanhos diferentes, uma por unidade
    LoadTextureImage("../../data/textures/textura_gramada.png");          // TextureImage6: grama
    LoadTextureImage("../../data/textures/textura_chao.png");             // TextureImage7: pedra
    LoadTextureImage("../../data/textures/textura_arvore.png");           // TextureImage8: árvore
    LoadTextureImage("../../data/textures/personagem_pele.jpg");          // TextureImage10: pele da personagem
    LoadTextureImage("../../data/textures/personagem_cabelo.jpg");        // TextureImage11: cabelo da personagem
    LoadTextureImage("../../data/textures/personagem_olho.png");          // TextureImage12: olhos da personagem
    LoadTextureImage("../../data/textures/vestido.jpg");                  // TextureImage13: vestido da personagem
    LoadTextureImage("../../data/textures/sapatos.jpg");                  // TextureImage14: sandálias da personagem

    // Texturas da corrida (evento bônus): todas na MESMA unidade de textura,
    // como camadas de um texture array ("TexturasCorrida" no shader), que
    // ocupa uma só unidade de textura (o OpenGL 3.3 só garante 16 unidades no
    // fragment shader; é o limite no macOS). A ORDEM define o número da camada
    // (CAMADA_* em shader_fragment.glsl). Todas têm o tamanho da pista; as
    // outras são geradas por tools/preparar_texturas_corrida.py.
    LoadTextureArray({
        "../../data/textures/estrada_3faixas.png",         // 0: pista de 3 faixas
        "../../data/textures/corrida/lataria.png",         // 1: lataria dos carros
        "../../data/textures/corrida/borracha.png",        // 2: pneus
        "../../data/textures/corrida/plastico.png",        // 3: cones, para-choques
        "../../data/textures/corrida/madeira_pintada.png", // 4: barreiras
        "../../data/textures/corrida/telha.png",           // 5: telhados
        "../../data/textures/corrida/concreto.png",        // 6: meio-fio
        "../../data/textures/corrida/aco.png",             // 7: postes
        "../../data/textures/corrida/penugem.png",         // 8: pássaros (ambiente da casa)
        "../../data/textures/corrida/reboco.png",          // 9: cenário: paredes das casas
        "../../data/textures/corrida/tabuas.png",          // 10: cenário: cercas, bancos
        "../../data/textures/corrida/casca.png",           // 11: cenário: troncos
        "../../data/textures/corrida/folhagem.png",        // 12: cenário: copas, arbustos
        "../../data/textures/corrida/rocha.png",           // 13: cenário: pedras
        "../../data/textures/corrida/papelao.png",         // 14: caixa de pizza (lixo)
        "../../data/textures/corrida/pizza.png",           // 15: fatia de pizza (comer)
    });
    if (g_NumLoadedTextures != (GLuint)NUM_TEXTURAS_PRINCIPAIS)
    {
        fprintf(stderr, "ERROR: atualize NOMES_TEXTURAS (main.cpp) com as texturas carregadas em main().\n");
        std::exit(EXIT_FAILURE);
    }

    // Céu da casa: metade de cima de três panoramas (dia, entardecer e
    // noite), em outro texture array (unidade UNIDADE_CEU). Ele é usado só
    // pelo programa de GPU do céu (shader_ceu_*.glsl), então não conta no
    // limite de 16 texturas do shader principal. Gerados por
    // tools/preparar_texturas_ambiente.py.
    LoadTextureArray({
        "../../data/textures/ceu/dia.jpg",        // 0
        "../../data/textures/ceu/entardecer.jpg", // 1
        "../../data/textures/ceu/noite.jpg",      // 2
    });

    // Mapa de sombra do sol (shadow mapping, veja sombras.h), na unidade
    // depois das texturas
    Sombras_Inicializar(UNIDADE_SOMBRA);

    // Construímos a representação de objetos geométricos através de malhas de triângulos
    ObjModel spheremodel("../../data/sphere.obj");
    ComputeNormals(&spheremodel);
    BuildTrianglesAndAddToVirtualScene(&spheremodel);

    ObjModel bunnymodel("../../data/bunny.obj");
    ComputeNormals(&bunnymodel);
    BuildTrianglesAndAddToVirtualScene(&bunnymodel);

    ObjModel cubemodel("../../data/cube.obj");
    ComputeNormals(&cubemodel);
    BuildTrianglesAndAddToVirtualScene(&cubemodel);

    // Móveis: modelos 3D do Furniture Kit da Kenney (CC0), convertidos por
    // tools/converter_modelos.py. Cada material do modelo é um objeto
    // separado ("sofa_carpet", "sofa_wood"...).
    const char* modelos_moveis[] = {
        "mesa", "cadeira", "sofa", "cama", "geladeira", "armario", "cozinha_pia",
        "vaso", "pia", "luminaria", "rack_tv", "televisao", "planta"
    };
    for (const char* nome : modelos_moveis)
    {
        std::string arquivo = std::string("../../data/models/") + nome + ".obj";
        ObjModel modelo(arquivo.c_str());
        ComputeNormals(&modelo);
        BuildTrianglesAndAddToVirtualScene(&modelo);
    }

    // Disposição inicial dos móveis da casa (veja cena.cpp)
    Cena_Inicializar();
    // Personagem com esqueleto, roupa e animações (animação esquelética),
    // gerada por tools/converter_personagem_quaternius.py
    if (!Esqueleto_Carregar("../../data/models/personagem.skin"))
        std::exit(EXIT_FAILURE);
    Personagem_Inicializar();
    Ambiente_Inicializar();
    Necessidades_Inicializar();
    Loja_Inicializar();
    Missoes_Inicializar();
    Camera_Inicializar();

    if ( argc > 1 )
    {
        ObjModel model(argv[1]);
        BuildTrianglesAndAddToVirtualScene(&model);
    }

    // Inicializamos o código para renderização de texto.
    TextRendering_Init();

    // Habilitamos o Z-buffer. Veja slides 104-116 do documento Aula_09_Projecoes.pdf.
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);

    // Habilitamos o Backface Culling. Veja slides 8-13 do documento Aula_02_Fundamentos_Matematicos.pdf, slides 23-34 do documento Aula_13_Clipping_and_Culling.pdf e slides 112-123 do documento Aula_14_Laboratorio_3_Revisao.pdf.
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    // Instante do quadro anterior, para calcular o delta t
    double tempo_anterior = glfwGetTime();

    // Ficamos em um loop infinito, renderizando, até que o usuário feche a janela
    while (!glfwWindowShouldClose(window))
    {
        // Delta t: tempo (em segundos) desde o quadro anterior. Todas as
        // animações e movimentos são multiplicados por ele, para que a
        // velocidade não dependa da taxa de quadros (FPS).
        double tempo_atual = glfwGetTime();
        float dt = (float)(tempo_atual - tempo_anterior);
        tempo_anterior = tempo_atual;
        if (dt > 0.1f) dt = 0.1f; // evita "saltos" se a janela travar

        // Evento bônus (corrida): enquanto ele acontece, a casa fica "pausada"
        // (só o relógio do jogo continua andando)
        bool corrida = Corrida_Ativa();
        if (corrida)
        {
            Corrida_Atualizar(window, dt);
            Necessidades_Atualizar(dt, 0.0f, false);
        }
        else
        {
            // O personagem só é controlado pelo mouse (menus de ação)
            if (Necessidades_Morto())
                Menu_Fechar();
            Personagem_Atualizar(dt);
            Menu_Atualizar(dt);
            // Parada à toa (sem andar nem fazer nada) as necessidades caem
            // mais rápido. Decorando a casa não conta: o jogador está ocupado.
            bool ocioso = g_Personagem.estado == EST_LIVRE && !g_Personagem.tem_destino &&
                          !g_Personagem.acao_pendente && !g_ModoDecoracao;
            float esforco = (g_Personagem.balanco > 0.5f) ? (g_PassoRapido ? 2.0f : 1.0f) : 0.0f;
            Necessidades_Atualizar(dt, esforco, ocioso);
            Camera_Atualizar(window, dt, g_Personagem.posicao);
            Cena_Atualizar(dt, g_Personagem.posicao); // portas e TV
            Ambiente_Atualizar(dt, g_Personagem.posicao); // trânsito e pássaros
        }
        Missoes_Atualizar(dt);

        // O personagem pode ter entrado no carro neste quadro
        corrida = Corrida_Ativa();

        // Aqui executamos as operações de renderização

        // Definimos a cor do "fundo" do framebuffer como branco.  Tal cor é
        // definida como coeficientes RGBA: Red, Green, Blue, Alpha; isto é:
        // Vermelho, Verde, Azul, Alpha (valor de transparência).
        // Conversaremos sobre sistemas de cores nas aulas de Modelos de Iluminação.
        //
        //           R     G     B     A
        glm::vec3 ceu = corrida ? Corrida_CorCeu() : Cena_CorCeu(); // muda com a hora do dia
        glClearColor(ceu.r, ceu.g, ceu.b, 1.0f);

        // "Pintamos" todos os pixels do framebuffer com a cor definida acima,
        // e também resetamos todos os pixels do Z-buffer (depth buffer).
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // Pedimos para a GPU utilizar o programa de GPU criado acima (contendo
        // os shaders de vértice e fragmentos).
        glUseProgram(g_GpuProgramID);

        // Matriz da câmera atual (livre ou do personagem). Veja camera.cpp.
        // Na corrida, câmera de perseguição atrás do carro (veja corrida.cpp).
        glm::mat4 view = corrida ? Corrida_MatrizView() : Camera_MatrizView();

        // Agora computamos a matriz de Projeção.
        glm::mat4 projection;

        // Note que, no sistema de coordenadas da câmera, os planos near e far
        // estão no sentido negativo! Veja slides 176-204 do documento Aula_09_Projecoes.pdf.
        float nearplane = -0.1f;  // Posição do "near plane"
        float farplane  = corrida ? -260.0f : -100.0f; // Posição do "far plane" (a estrada vai longe)

        if (g_UsePerspectiveProjection)
        {
            // Projeção Perspectiva.
            // Para definição do field of view (FOV), veja slides 205-215 do documento Aula_09_Projecoes.pdf.
            float field_of_view = 3.141592 / 3.0f;
            projection = Matrix_Perspective(field_of_view, g_ScreenRatio, nearplane, farplane);
        }
        else
        {
            // Projeção Ortográfica.
            // Para definição dos valores l, r, b, t ("left", "right", "bottom", "top"),
            // PARA PROJEÇÃO ORTOGRÁFICA veja slides 219-224 do documento Aula_09_Projecoes.pdf.
            float t = 8.0f;
            float b = -t;
            float r = t*g_ScreenRatio;
            float l = -r;
            projection = Matrix_Orthographic(l, r, b, t, nearplane, farplane);
        }

                // Enviamos as matrizes "view" e "projection" para a placa de vídeo
        // (GPU). Veja o arquivo "shader_vertex.glsl", onde estas são
        // efetivamente aplicadas em todos os pontos.
        glUniformMatrix4fv(g_view_uniform       , 1 , GL_FALSE , glm::value_ptr(view));
        glUniformMatrix4fv(g_projection_uniform , 1 , GL_FALSE , glm::value_ptr(projection));

        // Guardamos as matrizes para o mouse picking e atualizamos o móvel
        // que está "na mão" no modo decoração.
        g_MatrizView = view;
        g_MatrizProjection = projection;

        if (corrida)
        {
            // Evento bônus: estrada, obstáculos, moedas, carro e placar. As
            // sombras seguem o sol (ou a lua) do cenário da corrida.
            if (g_SombrasLigadas)
            {
                Sombras_Preparar(Corrida_FocoSombra(), 32.0f, Corrida_DirecaoLuz());
                Sombras_ComecarPasso();
                Cena_DefinirPassoSombra(true);
                Corrida_Desenhar();
                Cena_DefinirPassoSombra(false);

                int largura_fb, altura_fb;
                glfwGetFramebufferSize(window, &largura_fb, &altura_fb);
                Sombras_TerminarPasso(largura_fb, altura_fb);
                glUniformMatrix4fv(g_view_uniform       , 1 , GL_FALSE , glm::value_ptr(view));
                glUniformMatrix4fv(g_projection_uniform , 1 , GL_FALSE , glm::value_ptr(projection));
            }
            Sombras_Usar(true);
            Corrida_Desenhar();
            Corrida_DesenharHUD(window);
        }
        else
        {
            Cena_DefinirPosicaoCamera(glm::vec3(Camera_Posicao()));

            // Ponto do chão no centro da tela: o raio da câmera para a
            // frente (-z da câmera) encontra o plano y = 0
            glm::mat4 inv = glm::inverse(view);
            glm::vec3 origem = glm::vec3(inv[3]);
            glm::vec3 frente = -glm::normalize(glm::vec3(inv[2]));
            float t = (frente.y < -1e-3f) ? std::min(60.0f, -origem.y / frente.y) : 30.0f;
            glm::vec3 foco = origem + frente * t;
            Cena_DefinirFocoCamera(foco);
            Decoracao_Atualizar(RaioDoCursor(window));

            // Sombras, passo 1: a cena vista do sol, só profundidade. O mapa
            // cobre um quadrado em volta do ponto que a câmera olha, maior
            // quando a câmera está longe (veja sombras.h).
            if (g_SombrasLigadas)
            {
                float raio = std::max(12.0f, std::min(35.0f, 0.9f * t));
                Sombras_Preparar(foco, raio, Cena_DirecaoLuz());
                Sombras_ComecarPasso();
                Cena_DefinirPassoSombra(true);
                Cena_DefinirMatrizVisao(Sombras_Matriz()); // frustum culling do sol
                Cena_Desenhar();
                Ambiente_Desenhar();
                Personagem_Desenhar();
                Cena_DefinirPassoSombra(false);

                int largura_fb, altura_fb;
                glfwGetFramebufferSize(window, &largura_fb, &altura_fb);
                Sombras_TerminarPasso(largura_fb, altura_fb);
                glUniformMatrix4fv(g_view_uniform       , 1 , GL_FALSE , glm::value_ptr(view));
                glUniformMatrix4fv(g_projection_uniform , 1 , GL_FALSE , glm::value_ptr(projection));
            }
            // Passo 2: desenho normal, consultando o mapa
            Cena_DefinirMatrizVisao(projection * view);
            Sombras_Usar(true);

            // Céu (domo com os panoramas), atrás de tudo
            if (g_UsePerspectiveProjection)
                DesenharCeu(view, projection);

            // Desenhamos a casa, os móveis e o personagem, e a vida em volta
            // (carros na rua e pássaros)
            Cena_Desenhar();
            Ambiente_Desenhar();
            Personagem_Desenhar();

            // Marcador no chão: onde o jogador clicou (menu aberto) ou para onde
            // o personagem está indo
            if (Menu_Aberto() || g_Personagem.tem_destino)
            {
                glm::vec3 p = Menu_Aberto() ? Menu_Destino() : g_Personagem.destino;
                glm::mat4 marcador = Matrix_Translate(p.x, 0.01f, p.z) * Matrix_Scale(0.18f, 0.01f, 0.18f);
                glUniform4f(g_highlight_uniform, 0.10f, 0.75f, 0.20f, 1.0f);
                Cena_DesenharObjeto("the_sphere", marcador, MAT_UI);
                glUniform4f(g_highlight_uniform, 0.0f, 0.0f, 0.0f, 0.0f);
            }

            // Painel de estado (relógio, humor e necessidades) na parte de baixo
            Necessidades_Desenhar(window);

            float cursor_x, cursor_y;
            CursorNDC(window, cursor_x, cursor_y);

            // Missões e moedas (canto superior direito, abaixo do FPS); no
            // modo decoração, o catálogo da loja fica embaixo delas
            float base_missoes = Missoes_DesenharPainel(window, 1.0f - 1.45f * TextRendering_LineHeight(window));
            if (g_ModoDecoracao)
                Loja_DesenharCatalogo(window, base_missoes - 0.02f, cursor_x, cursor_y);

            // Menu "Vir aqui" (2D, por cima da cena)
            Menu_Desenhar(window, cursor_x, cursor_y);

            // Modo atual e controles
            TextRendering_ShowHUD(window);

            // Avisos ("+50 moedas"...) e tela de vitória, por cima de tudo
            UI_DesenharAvisos(window, dt);
            Missoes_DesenharVitoria(window);
            Necessidades_DesenharFimDeJogo(window);
        }

        // Imprimimos na tela informação sobre o número de quadros renderizados
        // por segundo (frames per second).
        TextRendering_ShowFramesPerSecond(window);

        // O framebuffer onde OpenGL executa as operações de renderização não
        // é o mesmo que está sendo mostrado para o usuário, caso contrário
        // seria possível ver artefatos conhecidos como "screen tearing". A
        // chamada abaixo faz a troca dos buffers, mostrando para o usuário
        // tudo que foi renderizado pelas funções acima.
        // Veja o link: https://en.wikipedia.org/w/index.php?title=Multiple_buffering&oldid=793452829#Double_buffering_in_computer_graphics
        glfwSwapBuffers(window);

        // Verificamos com o sistema operacional se houve alguma interação do
        // usuário (teclado, mouse, ...). Caso positivo, as funções de callback
        // definidas anteriormente usando glfwSet*Callback() serão chamadas
        // pela biblioteca GLFW.
        glfwPollEvents();
    }

    // Finalizamos o uso dos recursos do sistema operacional
    glfwTerminate();

    // Fim do programa
    return 0;
}

// Cria o "sampler" (como a textura é amostrada) usado por todas as texturas:
// repetição, mipmap trilinear e filtragem anisotrópica.
static GLuint CriarSampler()
{
    GLuint sampler_id;
    glGenSamplers(1, &sampler_id);

    // Veja slides 95-96 do documento Aula_20_Mapeamento_de_Texturas.pdf
    // GL_REPEAT: coordenadas de textura fora de [0,1] repetem a imagem, o
    // que permite "ladrilhar" pisos e paredes sem esticar a textura.
    glSamplerParameteri(sampler_id, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glSamplerParameteri(sampler_id, GL_TEXTURE_WRAP_T, GL_REPEAT);

    // Parâmetros de amostragem da textura.
    glSamplerParameteri(sampler_id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glSamplerParameteri(sampler_id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Filtragem anisotrópica: superfícies vistas em ângulo rasante (a pista
    // da corrida, o chão, a rua) ficam nítidas em vez de borradas. Só com
    // GL_LINEAR_MIPMAP_LINEAR, o mipmap é escolhido pela maior das duas
    // derivadas da textura na tela, o que borra a direção "comprimida".
    // É uma extensão (EXT/ARB_texture_filter_anisotropic, núcleo no OpenGL
    // 4.6) suportada por praticamente todas as GPUs; as constantes não estão
    // no glad do projeto, então são definidas aqui.
    {
        const GLenum TEXTURE_MAX_ANISOTROPY     = 0x84FE;
        const GLenum MAX_TEXTURE_MAX_ANISOTROPY = 0x84FF;
        if (glfwExtensionSupported("GL_EXT_texture_filter_anisotropic") ||
            glfwExtensionSupported("GL_ARB_texture_filter_anisotropic"))
        {
            GLfloat maximo = 1.0f;
            glGetFloatv(MAX_TEXTURE_MAX_ANISOTROPY, &maximo);
            glSamplerParameterf(sampler_id, TEXTURE_MAX_ANISOTROPY, std::min(16.0f, maximo));
        }
    }

    return sampler_id;
}

// Função que carrega uma imagem para ser utilizada como textura
void LoadTextureImage(const char* filename)
{
    printf("Carregando imagem \"%s\"... ", filename);

    // Primeiro fazemos a leitura da imagem do disco
    stbi_set_flip_vertically_on_load(true);
    int width;
    int height;
    int channels;
    unsigned char *data = stbi_load(filename, &width, &height, &channels, 3);

    if ( data == NULL )
    {
        fprintf(stderr, "ERROR: Cannot open image file \"%s\".\n", filename);
        std::exit(EXIT_FAILURE);
    }

    printf("OK (%dx%d).\n", width, height);

    // Agora criamos objetos na GPU com OpenGL para armazenar a textura
    GLuint texture_id;
    glGenTextures(1, &texture_id);
    GLuint sampler_id = CriarSampler();

    // Agora enviamos a imagem lida do disco para a GPU
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);

    GLuint textureunit = g_NumLoadedTextures;
    glActiveTexture(GL_TEXTURE0 + textureunit);
    glBindTexture(GL_TEXTURE_2D, texture_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindSampler(textureunit, sampler_id);

    stbi_image_free(data);

    g_NumLoadedTextures += 1;
}

// Carrega várias imagens DO MESMO TAMANHO como camadas de um texture array
// (GL_TEXTURE_2D_ARRAY), que ocupa uma única unidade de textura. No shader é
// um sampler2DArray, amostrado com vec3(u, v, camada).
void LoadTextureArray(const std::vector<std::string>& arquivos)
{
    int largura = 0, altura = 0;
    std::vector<unsigned char> camadas;
    stbi_set_flip_vertically_on_load(true);
    for (size_t i = 0; i < arquivos.size(); ++i)
    {
        printf("Carregando imagem \"%s\" (camada %d)... ", arquivos[i].c_str(), (int)i);
        int w, h, canais;
        unsigned char* data = stbi_load(arquivos[i].c_str(), &w, &h, &canais, 3);
        if (data == NULL)
        {
            fprintf(stderr, "ERROR: Cannot open image file \"%s\".\n", arquivos[i].c_str());
            std::exit(EXIT_FAILURE);
        }
        if (i == 0) { largura = w; altura = h; }
        if (w != largura || h != altura)
        {
            fprintf(stderr, "ERROR: \"%s\" tem %dx%d, mas as camadas do texture array devem ter o mesmo "
                            "tamanho, %dx%d (veja tools/preparar_texturas_corrida.py).\n", arquivos[i].c_str(), w, h, largura, altura);
            std::exit(EXIT_FAILURE);
        }
        camadas.insert(camadas.end(), data, data + (size_t)w * h * 3);
        stbi_image_free(data);
        printf("OK (%dx%d).\n", w, h);
    }

    GLuint texture_id;
    glGenTextures(1, &texture_id);
    GLuint sampler_id = CriarSampler();

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    GLuint textureunit = g_NumLoadedTextures;
    glActiveTexture(GL_TEXTURE0 + textureunit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture_id);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_SRGB8, largura, altura, (GLsizei)arquivos.size(),
                 0, GL_RGB, GL_UNSIGNED_BYTE, camadas.data());
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glBindSampler(textureunit, sampler_id);

    g_NumLoadedTextures += 1;
}

// Função que desenha um objeto armazenado em g_VirtualScene. Veja definição
// dos objetos na função BuildTrianglesAndAddToVirtualScene().
void DrawVirtualObject(const char* object_name)
{
    // Busca o objeto em g_VirtualScene UMA vez (cada busca no std::map cria
    // uma std::string e compara nomes; com ~1500 desenhos por quadro, as
    // várias buscas por desenho pesavam no tempo de CPU). Os nomes quase
    // sempre são literais, e o mesmo objeto ("the_cube") é desenhado muitas
    // vezes seguidas: guardamos o último encontrado (conferindo também o
    // texto, caso outro nome venha no mesmo endereço de memória).
    static const char*  ultimo_nome   = nullptr;
    static SceneObject* ultimo_objeto = nullptr;
    if (object_name != ultimo_nome || ultimo_objeto == nullptr ||
        std::strcmp(object_name, ultimo_objeto->name.c_str()) != 0)
    {
        ultimo_objeto = &g_VirtualScene[object_name];
        ultimo_nome   = object_name;
    }
    const SceneObject& obj = *ultimo_objeto;

    // "Ligamos" o VAO. Informamos que queremos utilizar os atributos de
    // vértices apontados pelo VAO criado pela função BuildTrianglesAndAddToVirtualScene().
    glBindVertexArray(obj.vertex_array_object_id);

    // Setamos as variáveis "bbox_min" e "bbox_max" do fragment shader
    // com os parâmetros da axis-aligned bounding box (AABB) do modelo.
    glUniform4f(g_bbox_min_uniform, obj.bbox_min.x, obj.bbox_min.y, obj.bbox_min.z, 1.0f);
    glUniform4f(g_bbox_max_uniform, obj.bbox_max.x, obj.bbox_max.y, obj.bbox_max.z, 1.0f);

    // Pedimos para a GPU rasterizar os vértices apontados pelo VAO.
    // Veja a documentação da função glDrawElements() em
    // http://docs.gl/gl3/glDrawElements.
    glDrawElements(obj.rendering_mode, (GLsizei)obj.num_indices, GL_UNSIGNED_INT,
                   (void*)(obj.first_index * sizeof(GLuint)));

    // "Desligamos" o VAO, evitando assim que operações posteriores venham a
    // alterar o mesmo. Isso evita bugs.
    glBindVertexArray(0);
}

// Nomes dos objetos de g_VirtualScene que começam com "prefixo".
std::vector<std::string> ObjetosComPrefixo(const std::string& prefixo)
{
    std::vector<std::string> nomes;
    for (const auto& item : g_VirtualScene)
        if (item.first.compare(0, prefixo.size(), prefixo) == 0)
            nomes.push_back(item.first);
    return nomes;
}

// Retorna a bounding box (em coordenadas do modelo) de um objeto da cena.
void GetVirtualObjectBBox(const char* object_name, glm::vec3& bbox_min, glm::vec3& bbox_max)
{
    bbox_min = g_VirtualScene[object_name].bbox_min;
    bbox_max = g_VirtualScene[object_name].bbox_max;
}

// Função que carrega os shaders de vértices e de fragmentos que serão
// utilizados para renderização. Veja slides 180-200 do documento Aula_03_Rendering_Pipeline_Grafico.pdf.
//
void LoadShadersFromFiles()
{
    // Note que o caminho para os arquivos "shader_vertex.glsl" e
    // "shader_fragment.glsl" estão fixados, sendo que assumimos a existência
    // da seguinte estrutura no sistema de arquivos:
    //
    //    + FCG_Lab_01/
    //    |
    //    +--+ bin/
    //    |  |
    //    |  +--+ Release/  (ou Debug/ ou Linux/)
    //    |     |
    //    |     o-- main.exe
    //    |
    //    +--+ src/
    //       |
    //       o-- shader_vertex.glsl
    //       |
    //       o-- shader_fragment.glsl
    //
    GLuint vertex_shader_id = LoadShader_Vertex("../../src/shader_vertex.glsl");
    GLuint fragment_shader_id = LoadShader_Fragment("../../src/shader_fragment.glsl");

    // Deletamos o programa de GPU anterior, caso ele exista.
    if ( g_GpuProgramID != 0 )
        glDeleteProgram(g_GpuProgramID);

    // Criamos um programa de GPU utilizando os shaders carregados acima.
    g_GpuProgramID = CreateGpuProgram(vertex_shader_id, fragment_shader_id);

    // Buscamos o endereço das variáveis definidas dentro do Vertex Shader.
    // Utilizaremos estas variáveis para enviar dados para a placa de vídeo
    // (GPU)! Veja arquivo "shader_vertex.glsl" e "shader_fragment.glsl".
    g_model_uniform      = glGetUniformLocation(g_GpuProgramID, "model"); // Variável da matriz "model"
    g_view_uniform       = glGetUniformLocation(g_GpuProgramID, "view"); // Variável da matriz "view" em shader_vertex.glsl
    g_projection_uniform = glGetUniformLocation(g_GpuProgramID, "projection"); // Variável da matriz "projection" em shader_vertex.glsl
    g_object_id_uniform  = glGetUniformLocation(g_GpuProgramID, "object_id"); // Variável "object_id" em shader_fragment.glsl
    g_bbox_min_uniform   = glGetUniformLocation(g_GpuProgramID, "bbox_min");
    g_bbox_max_uniform   = glGetUniformLocation(g_GpuProgramID, "bbox_max");
    g_object_scale_uniform   = glGetUniformLocation(g_GpuProgramID, "object_scale");
    g_sun_direction_uniform  = glGetUniformLocation(g_GpuProgramID, "sun_direction");
    g_lamp_position_uniform  = glGetUniformLocation(g_GpuProgramID, "lamp_position");
    g_lamp_count_uniform     = glGetUniformLocation(g_GpuProgramID, "lamp_count");
    g_highlight_uniform      = glGetUniformLocation(g_GpuProgramID, "highlight");
    g_sun_color_uniform      = glGetUniformLocation(g_GpuProgramID, "sun_color");
    g_ambient_color_uniform  = glGetUniformLocation(g_GpuProgramID, "ambient_color");
    g_lamp_color_uniform     = glGetUniformLocation(g_GpuProgramID, "lamp_color");
    g_time_uniform           = glGetUniformLocation(g_GpuProgramID, "time");
    g_tv_on_uniform          = glGetUniformLocation(g_GpuProgramID, "tv_on");
    g_fog_color_uniform      = glGetUniformLocation(g_GpuProgramID, "fog_color");
    g_base_color_uniform     = glGetUniformLocation(g_GpuProgramID, "base_color");
    g_fog_uniform            = glGetUniformLocation(g_GpuProgramID, "fog");
    g_farol_count_uniform    = glGetUniformLocation(g_GpuProgramID, "farol_count");
    g_farol_pos_uniform      = glGetUniformLocation(g_GpuProgramID, "farol_pos");
    g_farol_dir_uniform      = glGetUniformLocation(g_GpuProgramID, "farol_dir");
    g_farol_color_uniform    = glGetUniformLocation(g_GpuProgramID, "farol_color");

    // Variáveis em "shader_fragment.glsl" para acesso das imagens de textura
    glUseProgram(g_GpuProgramID);
    for (int i = 0; i < NUM_TEXTURAS_PRINCIPAIS; ++i)
        glUniform1i(glGetUniformLocation(g_GpuProgramID, NOMES_TEXTURAS[i]), i);
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "MapaSombra"), UNIDADE_SOMBRA);
    Sombras_BuscarUniforms(g_GpuProgramID);
    glUseProgram(0);

    // Programa de GPU do céu
    GLuint ceu_vertex   = LoadShader_Vertex("../../src/shader_ceu_vertex.glsl");
    GLuint ceu_fragment = LoadShader_Fragment("../../src/shader_ceu_fragment.glsl");
    if (g_CeuProgramID != 0)
        glDeleteProgram(g_CeuProgramID);
    g_CeuProgramID = CreateGpuProgram(ceu_vertex, ceu_fragment);
    g_ceu_view_uniform       = glGetUniformLocation(g_CeuProgramID, "view");
    g_ceu_projection_uniform = glGetUniformLocation(g_CeuProgramID, "projection");
    g_ceu_pesos_uniform      = glGetUniformLocation(g_CeuProgramID, "pesos");
    g_ceu_giros_uniform      = glGetUniformLocation(g_CeuProgramID, "giros");
    g_ceu_horizonte_uniform  = glGetUniformLocation(g_CeuProgramID, "cor_horizonte");
    glUseProgram(g_CeuProgramID);
    glUniform1i(glGetUniformLocation(g_CeuProgramID, "TexturasCeu"), UNIDADE_CEU);
    glUseProgram(0);
}

// Céu da casa: esfera unitária ("the_sphere") em volta da câmera, com os
// panoramas de dia, entardecer e noite misturados conforme a altura do sol.
// Técnica de skybox: a matriz view vai sem a translação (o céu acompanha a
// câmera) e o shader põe o domo na profundidade máxima. Desenhado antes da
// cena, sem escrever no Z-buffer.
void DesenharCeu(const glm::mat4& view, const glm::mat4& projection)
{
    float elevacao, azimute;
    Cena_InfoSol(elevacao, azimute);

    // Pesos de cada panorama (somam 1)
    auto suave = [](float a, float b, float x) {
        float t = std::max(0.0f, std::min(1.0f, (x - a) / (b - a)));
        return t * t * (3.0f - 2.0f * t);
    };
    float dia   = suave(0.08f, 0.35f, elevacao);
    float noite = 1.0f - suave(-0.18f, 0.02f, elevacao);
    float tarde = std::max(0.0f, 1.0f - dia - noite);
    float soma  = dia + tarde + noite;

    // Giro de cada panorama (fração de volta): o sol pintado na foto
    // (coluna U_SOL, medida por tools/preparar_texturas_ambiente.py) fica na
    // direção do sol da cena. Como o sol anda ao longo do dia, as nuvens
    // andam junto. As estrelas dão uma volta por dia do jogo.
    const float U_SOL_DIA = 0.499f, U_SOL_ENTARDECER = 0.500f;
    float volta_sol = azimute / (2.0f * 3.14159265f);
    float giro_estrelas = Relogio_MinutosTotais() / (24.0f * 60.0f);

    glm::mat4 rotacao = view;
    rotacao[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f); // tira a translação da câmera
    glm::vec3 horizonte = Cena_CorCeu();

    glUseProgram(g_CeuProgramID);
    glUniformMatrix4fv(g_ceu_view_uniform, 1, GL_FALSE, glm::value_ptr(rotacao));
    glUniformMatrix4fv(g_ceu_projection_uniform, 1, GL_FALSE, glm::value_ptr(projection));
    glUniform3f(g_ceu_pesos_uniform, dia / soma, tarde / soma, noite / soma);
    glUniform3f(g_ceu_giros_uniform, U_SOL_DIA - volta_sol, U_SOL_ENTARDECER - volta_sol, giro_estrelas);
    glUniform3f(g_ceu_horizonte_uniform, horizonte.r, horizonte.g, horizonte.b);

    // Vemos a esfera por dentro: sem descarte de faces; sem escrever no
    // Z-buffer e com LEQUAL (o domo fica exatamente na profundidade 1)
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    const SceneObject& esfera = g_VirtualScene["the_sphere"];
    glBindVertexArray(esfera.vertex_array_object_id);
    glDrawElements(esfera.rendering_mode, (GLsizei)esfera.num_indices, GL_UNSIGNED_INT,
                   (void*)(esfera.first_index * sizeof(GLuint)));
    glBindVertexArray(0);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);

    glUseProgram(g_GpuProgramID);
}

// Função que pega a matriz M e guarda a mesma no topo da pilha
void PushMatrix(glm::mat4 M)
{
    g_MatrixStack.push(M);
}

// Função que remove a matriz atualmente no topo da pilha e armazena a mesma na variável M
void PopMatrix(glm::mat4& M)
{
    if ( g_MatrixStack.empty() )
    {
        M = Matrix_Identity();
    }
    else
    {
        M = g_MatrixStack.top();
        g_MatrixStack.pop();
    }
}

// Função que computa as normais de um ObjModel, caso elas não tenham sido
// especificadas dentro do arquivo ".obj"
void ComputeNormals(ObjModel* model)
{
    if ( !model->attrib.normals.empty() )
        return;

    // Primeiro computamos as normais para todos os TRIÂNGULOS.
    // Segundo, computamos as normais dos VÉRTICES através do método proposto
    // por Gouraud, onde a normal de cada vértice vai ser a média das normais de
    // todas as faces que compartilham este vértice e que pertencem ao mesmo "smoothing group".

    // Obtemos a lista dos smoothing groups que existem no objeto
    std::set<unsigned int> sgroup_ids;
    for (size_t shape = 0; shape < model->shapes.size(); ++shape)
    {
        size_t num_triangles = model->shapes[shape].mesh.num_face_vertices.size();

        assert(model->shapes[shape].mesh.smoothing_group_ids.size() == num_triangles);

        for (size_t triangle = 0; triangle < num_triangles; ++triangle)
        {
            assert(model->shapes[shape].mesh.num_face_vertices[triangle] == 3);
            unsigned int sgroup = model->shapes[shape].mesh.smoothing_group_ids[triangle];
            assert(sgroup >= 0);
            sgroup_ids.insert(sgroup);
        }
    }

    size_t num_vertices = model->attrib.vertices.size() / 3;
    model->attrib.normals.reserve( 3*num_vertices );

    // Processamos um smoothing group por vez
    for (const unsigned int & sgroup : sgroup_ids)
    {
        std::vector<int> num_triangles_per_vertex(num_vertices, 0);
        std::vector<glm::vec4> vertex_normals(num_vertices, glm::vec4(0.0f,0.0f,0.0f,0.0f));

        // Acumulamos as normais dos vértices de todos triângulos deste smoothing group
        for (size_t shape = 0; shape < model->shapes.size(); ++shape)
        {
            size_t num_triangles = model->shapes[shape].mesh.num_face_vertices.size();

            for (size_t triangle = 0; triangle < num_triangles; ++triangle)
            {
                unsigned int sgroup_tri = model->shapes[shape].mesh.smoothing_group_ids[triangle];

                if (sgroup_tri != sgroup)
                    continue;

                glm::vec4  vertices[3];
                for (size_t vertex = 0; vertex < 3; ++vertex)
                {
                    tinyobj::index_t idx = model->shapes[shape].mesh.indices[3*triangle + vertex];
                    const float vx = model->attrib.vertices[3*idx.vertex_index + 0];
                    const float vy = model->attrib.vertices[3*idx.vertex_index + 1];
                    const float vz = model->attrib.vertices[3*idx.vertex_index + 2];
                    vertices[vertex] = glm::vec4(vx,vy,vz,1.0);
                }

                const glm::vec4  a = vertices[0];
                const glm::vec4  b = vertices[1];
                const glm::vec4  c = vertices[2];

                const glm::vec4  n = crossproduct(b-a,c-a);

                for (size_t vertex = 0; vertex < 3; ++vertex)
                {
                    tinyobj::index_t idx = model->shapes[shape].mesh.indices[3*triangle + vertex];
                    num_triangles_per_vertex[idx.vertex_index] += 1;
                    vertex_normals[idx.vertex_index] += n;
                }
            }
        }

        // Computamos a média das normais acumuladas
        std::vector<size_t> normal_indices(num_vertices, 0);

        for (size_t vertex_index = 0; vertex_index < vertex_normals.size(); ++vertex_index)
        {
            if (num_triangles_per_vertex[vertex_index] == 0)
                continue;

            glm::vec4 n = vertex_normals[vertex_index] / (float)num_triangles_per_vertex[vertex_index];
            n /= norm(n);

            model->attrib.normals.push_back( n.x );
            model->attrib.normals.push_back( n.y );
            model->attrib.normals.push_back( n.z );

            size_t normal_index = (model->attrib.normals.size() / 3) - 1;
            normal_indices[vertex_index] = normal_index;
        }

        // Escrevemos os índices das normais para os vértices dos triângulos deste smoothing group
        for (size_t shape = 0; shape < model->shapes.size(); ++shape)
        {
            size_t num_triangles = model->shapes[shape].mesh.num_face_vertices.size();

            for (size_t triangle = 0; triangle < num_triangles; ++triangle)
            {
                unsigned int sgroup_tri = model->shapes[shape].mesh.smoothing_group_ids[triangle];

                if (sgroup_tri != sgroup)
                    continue;

                for (size_t vertex = 0; vertex < 3; ++vertex)
                {
                    tinyobj::index_t idx = model->shapes[shape].mesh.indices[3*triangle + vertex];
                    model->shapes[shape].mesh.indices[3*triangle + vertex].normal_index =
                        normal_indices[ idx.vertex_index ];
                }
            }
        }

    }
}

// Constrói triângulos para futura renderização a partir de um ObjModel.
void BuildTrianglesAndAddToVirtualScene(ObjModel* model)
{
    GLuint vertex_array_object_id;
    glGenVertexArrays(1, &vertex_array_object_id);
    glBindVertexArray(vertex_array_object_id);

    std::vector<GLuint> indices;
    std::vector<float>  model_coefficients;
    std::vector<float>  normal_coefficients;
    std::vector<float>  texture_coefficients;

    for (size_t shape = 0; shape < model->shapes.size(); ++shape)
    {
        size_t first_index = indices.size();
        size_t num_triangles = model->shapes[shape].mesh.num_face_vertices.size();

        // Em 2026-05-18, corrigido bug encontrado pelo aluno Arthur Prediger:
        // std::numeric_limits<float>::min() retorna o menor valor positivo
        // normalizado representável, não o menor valor possível (negativo). Para
        // inicializar o limite máximo da bounding box com um valor "muito
        // pequeno", deve ser usado std::numeric_limits<float>::lowest()
        const float minval = std::numeric_limits<float>::lowest();
        const float maxval = std::numeric_limits<float>::max();

        glm::vec3 bbox_min = glm::vec3(maxval,maxval,maxval);
        glm::vec3 bbox_max = glm::vec3(minval,minval,minval);

        for (size_t triangle = 0; triangle < num_triangles; ++triangle)
        {
            assert(model->shapes[shape].mesh.num_face_vertices[triangle] == 3);

            for (size_t vertex = 0; vertex < 3; ++vertex)
            {
                tinyobj::index_t idx = model->shapes[shape].mesh.indices[3*triangle + vertex];

                indices.push_back(first_index + 3*triangle + vertex);

                const float vx = model->attrib.vertices[3*idx.vertex_index + 0];
                const float vy = model->attrib.vertices[3*idx.vertex_index + 1];
                const float vz = model->attrib.vertices[3*idx.vertex_index + 2];
                //printf("tri %d vert %d = (%.2f, %.2f, %.2f)\n", (int)triangle, (int)vertex, vx, vy, vz);
                model_coefficients.push_back( vx ); // X
                model_coefficients.push_back( vy ); // Y
                model_coefficients.push_back( vz ); // Z
                model_coefficients.push_back( 1.0f ); // W

                bbox_min.x = std::min(bbox_min.x, vx);
                bbox_min.y = std::min(bbox_min.y, vy);
                bbox_min.z = std::min(bbox_min.z, vz);
                bbox_max.x = std::max(bbox_max.x, vx);
                bbox_max.y = std::max(bbox_max.y, vy);
                bbox_max.z = std::max(bbox_max.z, vz);

                // Inspecionando o código da tinyobjloader, o aluno Bernardo
                // Sulzbach (2017/1) apontou que a maneira correta de testar se
                // existem normais e coordenadas de textura no ObjModel é
                // comparando se o índice retornado é -1. Fazemos isso abaixo.

                if ( idx.normal_index != -1 )
                {
                    const float nx = model->attrib.normals[3*idx.normal_index + 0];
                    const float ny = model->attrib.normals[3*idx.normal_index + 1];
                    const float nz = model->attrib.normals[3*idx.normal_index + 2];
                    normal_coefficients.push_back( nx ); // X
                    normal_coefficients.push_back( ny ); // Y
                    normal_coefficients.push_back( nz ); // Z
                    normal_coefficients.push_back( 0.0f ); // W
                }

                if ( idx.texcoord_index != -1 )
                {
                    const float u = model->attrib.texcoords[2*idx.texcoord_index + 0];
                    const float v = model->attrib.texcoords[2*idx.texcoord_index + 1];
                    texture_coefficients.push_back( u );
                    texture_coefficients.push_back( v );
                }
            }
        }

        size_t last_index = indices.size() - 1;

        SceneObject theobject;
        theobject.name           = model->shapes[shape].name;
        theobject.first_index    = first_index; // Primeiro índice
        theobject.num_indices    = last_index - first_index + 1; // Número de indices
        theobject.rendering_mode = GL_TRIANGLES;       // Índices correspondem ao tipo de rasterização GL_TRIANGLES.
        theobject.vertex_array_object_id = vertex_array_object_id;

        theobject.bbox_min = bbox_min;
        theobject.bbox_max = bbox_max;

        g_VirtualScene[model->shapes[shape].name] = theobject;
    }

    GLuint VBO_model_coefficients_id;
    glGenBuffers(1, &VBO_model_coefficients_id);
    glBindBuffer(GL_ARRAY_BUFFER, VBO_model_coefficients_id);
    glBufferData(GL_ARRAY_BUFFER, model_coefficients.size() * sizeof(float), NULL, GL_STATIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, model_coefficients.size() * sizeof(float), model_coefficients.data());
    GLuint location = 0; // "(location = 0)" em "shader_vertex.glsl"
    GLint  number_of_dimensions = 4; // vec4 em "shader_vertex.glsl"
    glVertexAttribPointer(location, number_of_dimensions, GL_FLOAT, GL_FALSE, 0, 0);
    glEnableVertexAttribArray(location);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    if ( !normal_coefficients.empty() )
    {
        GLuint VBO_normal_coefficients_id;
        glGenBuffers(1, &VBO_normal_coefficients_id);
        glBindBuffer(GL_ARRAY_BUFFER, VBO_normal_coefficients_id);
        glBufferData(GL_ARRAY_BUFFER, normal_coefficients.size() * sizeof(float), NULL, GL_STATIC_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, normal_coefficients.size() * sizeof(float), normal_coefficients.data());
        location = 1; // "(location = 1)" em "shader_vertex.glsl"
        number_of_dimensions = 4; // vec4 em "shader_vertex.glsl"
        glVertexAttribPointer(location, number_of_dimensions, GL_FLOAT, GL_FALSE, 0, 0);
        glEnableVertexAttribArray(location);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    if ( !texture_coefficients.empty() )
    {
        GLuint VBO_texture_coefficients_id;
        glGenBuffers(1, &VBO_texture_coefficients_id);
        glBindBuffer(GL_ARRAY_BUFFER, VBO_texture_coefficients_id);
        glBufferData(GL_ARRAY_BUFFER, texture_coefficients.size() * sizeof(float), NULL, GL_STATIC_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, texture_coefficients.size() * sizeof(float), texture_coefficients.data());
        location = 2; // "(location = 1)" em "shader_vertex.glsl"
        number_of_dimensions = 2; // vec2 em "shader_vertex.glsl"
        glVertexAttribPointer(location, number_of_dimensions, GL_FLOAT, GL_FALSE, 0, 0);
        glEnableVertexAttribArray(location);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    GLuint indices_id;
    glGenBuffers(1, &indices_id);

    // "Ligamos" o buffer. Note que o tipo agora é GL_ELEMENT_ARRAY_BUFFER.
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices_id);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint), NULL, GL_STATIC_DRAW);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, indices.size() * sizeof(GLuint), indices.data());
    // glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0); // XXX Errado!
    //

    // "Desligamos" o VAO, evitando assim que operações posteriores venham a
    // alterar o mesmo. Isso evita bugs.
    glBindVertexArray(0);
}

// Carrega um Vertex Shader de um arquivo GLSL. Veja definição de LoadShader() abaixo.
GLuint LoadShader_Vertex(const char* filename)
{
    // Criamos um identificador (ID) para este shader, informando que o mesmo
    // será aplicado nos vértices.
    GLuint vertex_shader_id = glCreateShader(GL_VERTEX_SHADER);

    // Carregamos e compilamos o shader
    LoadShader(filename, vertex_shader_id);

    // Retorna o ID gerado acima
    return vertex_shader_id;
}

// Carrega um Fragment Shader de um arquivo GLSL . Veja definição de LoadShader() abaixo.
GLuint LoadShader_Fragment(const char* filename)
{
    // Criamos um identificador (ID) para este shader, informando que o mesmo
    // será aplicado nos fragmentos.
    GLuint fragment_shader_id = glCreateShader(GL_FRAGMENT_SHADER);

    // Carregamos e compilamos o shader
    LoadShader(filename, fragment_shader_id);

    // Retorna o ID gerado acima
    return fragment_shader_id;
}

// Função auxilar, utilizada pelas duas funções acima. Carrega código de GPU de
// um arquivo GLSL e faz sua compilação.
void LoadShader(const char* filename, GLuint shader_id)
{
    // Lemos o arquivo de texto indicado pela variável "filename"
    // e colocamos seu conteúdo em memória, apontado pela variável
    // "shader_string".
    std::ifstream file;
    try {
        file.exceptions(std::ifstream::failbit);
        file.open(filename);
    } catch ( std::exception& e ) {
        fprintf(stderr, "ERROR: Cannot open file \"%s\".\n", filename);
        std::exit(EXIT_FAILURE);
    }
    std::stringstream shader;
    shader << file.rdbuf();
    std::string str = shader.str();
    const GLchar* shader_string = str.c_str();
    const GLint   shader_string_length = static_cast<GLint>( str.length() );

    // Define o código do shader GLSL, contido na string "shader_string"
    glShaderSource(shader_id, 1, &shader_string, &shader_string_length);

    // Compila o código do shader GLSL (em tempo de execução)
    glCompileShader(shader_id);

    // Verificamos se ocorreu algum erro ou "warning" durante a compilação
    GLint compiled_ok;
    glGetShaderiv(shader_id, GL_COMPILE_STATUS, &compiled_ok);

    GLint log_length = 0;
    glGetShaderiv(shader_id, GL_INFO_LOG_LENGTH, &log_length);

    // Alocamos memória para guardar o log de compilação.
    // A chamada "new" em C++ é equivalente ao "malloc()" do C.
    GLchar* log = new GLchar[log_length];
    glGetShaderInfoLog(shader_id, log_length, &log_length, log);

    // Imprime no terminal qualquer erro ou "warning" de compilação
    if ( log_length != 0 )
    {
        std::string  output;

        if ( !compiled_ok )
        {
            output += "ERROR: OpenGL compilation of \"";
            output += filename;
            output += "\" failed.\n";
            output += "== Start of compilation log\n";
            output += log;
            output += "== End of compilation log\n";
        }
        else
        {
            output += "WARNING: OpenGL compilation of \"";
            output += filename;
            output += "\".\n";
            output += "== Start of compilation log\n";
            output += log;
            output += "== End of compilation log\n";
        }

        fprintf(stderr, "%s", output.c_str());
    }

    // A chamada "delete" em C++ é equivalente ao "free()" do C
    delete [] log;
}

// Esta função cria um programa de GPU, o qual contém obrigatoriamente um
// Vertex Shader e um Fragment Shader.
GLuint CreateGpuProgram(GLuint vertex_shader_id, GLuint fragment_shader_id)
{
    // Criamos um identificador (ID) para este programa de GPU
    GLuint program_id = glCreateProgram();

    // Definição dos dois shaders GLSL que devem ser executados pelo programa
    glAttachShader(program_id, vertex_shader_id);
    glAttachShader(program_id, fragment_shader_id);

    // Linkagem dos shaders acima ao programa
    glLinkProgram(program_id);

    // Verificamos se ocorreu algum erro durante a linkagem
    GLint linked_ok = GL_FALSE;
    glGetProgramiv(program_id, GL_LINK_STATUS, &linked_ok);

    // Imprime no terminal qualquer erro de linkagem
    if ( linked_ok == GL_FALSE )
    {
        GLint log_length = 0;
        glGetProgramiv(program_id, GL_INFO_LOG_LENGTH, &log_length);

        // Alocamos memória para guardar o log de compilação.
        // A chamada "new" em C++ é equivalente ao "malloc()" do C.
        GLchar* log = new GLchar[log_length];

        glGetProgramInfoLog(program_id, log_length, &log_length, log);

        std::string output;

        output += "ERROR: OpenGL linking of program failed.\n";
        output += "== Start of link log\n";
        output += log;
        output += "\n== End of link log\n";

        // A chamada "delete" em C++ é equivalente ao "free()" do C
        delete [] log;

        fprintf(stderr, "%s", output.c_str());
    }

    // Os "Shader Objects" podem ser marcados para deleção após serem linkados 
    glDeleteShader(vertex_shader_id);
    glDeleteShader(fragment_shader_id);

    // Retornamos o ID gerado acima
    return program_id;
}

// Definição da função que será chamada sempre que a janela do sistema
// operacional for redimensionada, por consequência alterando o tamanho do
// "framebuffer" (região de memória onde são armazenados os pixels da imagem).
void FramebufferSizeCallback(GLFWwindow* window, int width, int height)
{
    // Indicamos que queremos renderizar em toda região do framebuffer. A
    // função "glViewport" define o mapeamento das "normalized device
    // coordinates" (NDC) para "pixel coordinates".  Essa é a operação de
    // "Screen Mapping" ou "Viewport Mapping" vista em aula ({+ViewportMapping2+}).
    glViewport(0, 0, width, height);

    // Atualizamos também a razão que define a proporção da janela (largura /
    // altura), a qual será utilizada na definição das matrizes de projeção,
    // tal que não ocorra distorções durante o processo de "Screen Mapping"
    // acima, quando NDC é mapeado para coordenadas de pixels. Veja slides 205-215 do documento Aula_09_Projecoes.pdf.
    //
    // O cast para float é necessário pois números inteiros são arredondados ao
    // serem divididos!
    g_ScreenRatio = (float)width / height;
}

// Variáveis globais que armazenam a última posição do cursor do mouse, para
// que possamos calcular quanto que o mouse se movimentou entre dois instantes
// de tempo. Utilizadas no callback CursorPosCallback() abaixo.
double g_LastCursorPosX, g_LastCursorPosY;

// Constrói o raio que sai da câmera e passa pelo pixel onde está o cursor
// (mouse picking). Para isso "desfazemos" a projeção e a câmera: pegamos o
// pixel em coordenadas normalizadas (NDC), em dois valores de profundidade, e
// aplicamos a inversa de (projection * view) para obter dois pontos no mundo.
Raio RaioDoCursor(GLFWwindow* window)
{
    double mx, my;
    glfwGetCursorPos(window, &mx, &my);
    int largura, altura;
    glfwGetWindowSize(window, &largura, &altura);
    if (largura <= 0 || altura <= 0)
        largura = altura = 1;

    float x = 2.0f * (float)mx / largura - 1.0f;
    float y = 1.0f - 2.0f * (float)my / altura; // y da tela cresce para baixo

    glm::mat4 inversa = glm::inverse(g_MatrizProjection * g_MatrizView);
    glm::vec4 a = inversa * glm::vec4(x, y, -1.0f, 1.0f);
    glm::vec4 b = inversa * glm::vec4(x, y,  1.0f, 1.0f);
    glm::vec3 pa = glm::vec3(a) / a.w;
    glm::vec3 pb = glm::vec3(b) / b.w;

    // O ponto mais perto da câmera é a origem do raio
    glm::vec3 c = glm::vec3(Camera_Posicao());
    if (glm::length(pb - c) < glm::length(pa - c))
        std::swap(pa, pb);

    Raio r;
    r.origem  = pa;
    r.direcao = glm::normalize(pb - pa);
    return r;
}

// Posição do cursor em coordenadas normalizadas da tela (NDC): -1 a 1, y para cima
void CursorNDC(GLFWwindow* window, float& x, float& y)
{
    double mx, my;
    glfwGetCursorPos(window, &mx, &my);
    int largura, altura;
    glfwGetWindowSize(window, &largura, &altura);
    if (largura <= 0 || altura <= 0)
        largura = altura = 1;
    x = 2.0f * (float)mx / largura - 1.0f;
    y = 1.0f - 2.0f * (float)my / altura;
}

// Função callback chamada sempre que o usuário aperta algum dos botões do mouse
void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods)
{
    // Na corrida o mouse não é usado; na tela de vitória, só o teclado
    if (Corrida_Ativa() || Missoes_TelaVitoria())
    {
        g_RightMouseButtonPressed = false;
        return;
    }

    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS)
    {
        // Cliques no painel de baixo não atingem a cena
        float px, py;
        CursorNDC(window, px, py);
        if (py < Necessidades_TopoPainel(window))
            return;

        // Morta: nada a fazer até recomeçar (tecla N)
        if (Necessidades_Morto())
            return;

        Raio raio = RaioDoCursor(window);

        // Catálogo da loja (modo decoração): compra o item clicado
        if (g_ModoDecoracao && Loja_CursorNoCatalogo(px, py))
        {
            int item = Loja_ItemNoCursor(px, py);
            if (item >= 0)
                Decoracao_Comprar(item, raio);
            return;
        }

        if (g_ModoDecoracao)
        {
            // Pega ou solta um móvel
            Decoracao_Clique(raio);
        }
        else
        {
            // Modo jogo:
            //   - clique no personagem: câmera passa a segui-lo;
            //   - clique em um móvel: menu com as ações dele;
            //   - clique no chão: menu "Vir aqui".
            // O personagem só age quando o jogador escolhe uma opção.
            float x, y;
            CursorNDC(window, x, y);
            float t;
            if (Menu_Aberto())
                Menu_Clique(window, x, y);
            else if (Intersecao_Raio_AABB(raio, Personagem_AABB(), t))
                Camera_Definir(CAMERA_PERSONAGEM);
            else
            {
                glm::vec3 chao(0.0f);
                bool tem_chao = Intersecao_Raio_PlanoY(raio, 0.0f, t);
                if (tem_chao)
                    chao = raio.origem + t * raio.direcao;

                int movel = Cena_MovelAtingido(raio);
                std::vector<Acao> acoes = Personagem_AcoesDoMovel(movel);
                if (!acoes.empty())
                    Menu_Abrir(x, y, chao, movel, acoes);
                else if (tem_chao)
                    Menu_Abrir(x, y, chao, -1, std::vector<Acao>(1, ACAO_IR));
            }
        }
    }

    // Botão direito: girar a câmera enquanto estiver pressionado
    if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_PRESS)
    {
        Menu_Fechar(); // o menu fica preso à tela; ao girar a câmera ele fecha
        glfwGetCursorPos(window, &g_LastCursorPosX, &g_LastCursorPosY);
        g_RightMouseButtonPressed = true;
    }
    if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_RELEASE)
    {
        g_RightMouseButtonPressed = false;
    }
}

// Função callback chamada sempre que o usuário movimentar o cursor do mouse em
// cima da janela OpenGL.
void CursorPosCallback(GLFWwindow* window, double xpos, double ypos)
{
    if (g_RightMouseButtonPressed)
    {
        float dx = xpos - g_LastCursorPosX;
        float dy = ypos - g_LastCursorPosY;
        Camera_Girar(dx, dy);
    }

    g_LastCursorPosX = xpos;
    g_LastCursorPosY = ypos;
}

// Função callback chamada sempre que o usuário movimenta a "rodinha" do mouse.
void ScrollCallback(GLFWwindow* window, double xoffset, double yoffset)
{
    if (Corrida_Ativa())
        return;
    Camera_Rodinha((float)yoffset);
}

void Correcao_KeyCallback(int key, int action, int mod);

// Definição da função que será chamada sempre que o usuário pressionar alguma
// tecla do teclado. Veja http://www.glfw.org/docs/latest/input_guide.html#input_key
void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mod)
{
    // =======================
    // Não modifique esta chamada! Ela é utilizada para correção automatizada dos
    // laboratórios. Deve ser sempre o primeiro comando desta função KeyCallback().
    Correcao_KeyCallback(key, action, mod);
    // =======================

    if (action != GLFW_PRESS)
        return;

    // Evento bônus: só as teclas da corrida (Esc encerra, Enter volta para
    // casa), além de recarregar os shaders
    if (Corrida_Ativa())
    {
        if (key == GLFW_KEY_R)
            LoadShadersFromFiles();
        Corrida_Tecla(key);
        return;
    }

    // Tela de vitória: Enter fecha (as outras teclas ficam bloqueadas)
    if (Missoes_TelaVitoria())
    {
        Missoes_Tecla(key);
        return;
    }

    // ESC: cancela o móvel na mão (modo decoração) ou fecha o jogo.
    if (key == GLFW_KEY_ESCAPE)
    {
        if (Menu_Aberto())
            Menu_Fechar();
        else if (g_ModoDecoracao && Decoracao_Carregando())
            Decoracao_Tecla(key, RaioDoCursor(window));
        else
            glfwSetWindowShouldClose(window, GL_TRUE);
        return;
    }

    // Personagem morta: só N (recomeçar) e as teclas de visualização
    if (Necessidades_Morto())
    {
        if (key == GLFW_KEY_N)
        {
            // Recomeça do zero: casa, moedas, missões e relógio
            Menu_Fechar();
            if (g_ModoDecoracao)
            {
                Decoracao_AlternarModo();
                Camera_VistaDeCima(false);
            }
            Necessidades_Inicializar();
            Cena_Inicializar();
            Personagem_Inicializar();
            Loja_Inicializar();
            Missoes_Inicializar();
            UI_Aviso("Novo jogo! Cuide bem da personagem desta vez.", true);
        }
        else if (key != GLFW_KEY_V && key != GLFW_KEY_G && key != GLFW_KEY_H &&
                 key != GLFW_KEY_P && key != GLFW_KEY_O && key != GLFW_KEY_R)
            return;
    }

    // C: troca de câmera (casa -> personagem -> livre), em curva de Bézier
    if (key == GLFW_KEY_C && !g_ModoDecoracao)
        Camera_Alternar();

    // V: paredes recortadas / paredes altas
    if (key == GLFW_KEY_V)
        g_ParedesRecortadas = !g_ParedesRecortadas;

    // Tab: liga/desliga o modo decoração (câmera vai para a vista de cima)
    if (key == GLFW_KEY_TAB)
    {
        Menu_Fechar();
        Decoracao_AlternarModo();
        Camera_VistaDeCima(g_ModoDecoracao);
    }

    // F5 / F9: salva / carrega a casa (móveis e moedas) em data/casa_salva.txt.
    // Não dá para carregar com um móvel na mão no modo decoração.
    if (key == GLFW_KEY_F5)
        Salvamento_Salvar();
    if (key == GLFW_KEY_F9)
    {
        if (g_ModoDecoracao && Decoracao_Carregando())
            UI_Aviso("Solte ou cancele o movel antes de carregar", false);
        else
        {
            Menu_Fechar();
            Salvamento_Carregar();
        }
    }

    // F: passo rápido da personagem
    if (key == GLFW_KEY_F)
    {
        g_PassoRapido = !g_PassoRapido;
        UI_Aviso(g_PassoRapido ? "Passo rapido: ela anda mais rapido, mas cansa mais" : "Passo normal", true);
    }

    // G: liga/desliga as sombras do sol (shadow mapping)
    if (key == GLFW_KEY_G)
        g_SombrasLigadas = !g_SombrasLigadas;

    // T: velocidade do relógio do jogo (1x, 10x, 60x)
    if (key == GLFW_KEY_T)
        Relogio_AlternarVelocidade();

    // P / O: projeção perspectiva / ortográfica
    if (key == GLFW_KEY_P)
        g_UsePerspectiveProjection = true;
    if (key == GLFW_KEY_O)
        g_UsePerspectiveProjection = false;

    // H: mostra/esconde o texto na tela
    if (key == GLFW_KEY_H)
        g_ShowInfoText = !g_ShowInfoText;

    // R: recarrega os shaders
    if (key == GLFW_KEY_R)
    {
        LoadShadersFromFiles();
        fprintf(stdout,"Shaders recarregados!\n");
        fflush(stdout);
    }

    // Demais teclas do modo decoração (0-9, Q, E, Delete)
    Decoracao_Tecla(key, RaioDoCursor(window));
}

// Texto na tela com o modo atual e os controles
void TextRendering_ShowHUD(GLFWwindow* window)
{
    if ( !g_ShowInfoText )
        return;

    // Junta as linhas primeiro, para desenhar um fundo claro atrás delas
    // (o texto é preto e ficaria ilegível contra o céu à noite)
    std::vector<std::string> linhas;
    auto escreve = [&](const std::string& s) { linhas.push_back(s); };

    std::string camera;
    if (g_TipoCamera == CAMERA_CASA)
        camera = "Camera CASA: botao direito gira/inclina, rodinha zoom, WASD move";
    else if (g_TipoCamera == CAMERA_LIVRE)
        camera = "Camera LIVRE: WASD move, Espaco/Ctrl sobe/desce, botao direito gira";
    else
        camera = "Camera PERSONAGEM: botao direito gira, rodinha zoom";
    escreve(camera + "   [C troca]");

    escreve(std::string(g_ParedesRecortadas ? "Paredes: recortadas [V]" : "Paredes: altas [V]") +
            "   Sombras: " + (g_SombrasLigadas ? "sim" : "nao") + " [G]   Tempo: T");
    escreve(std::string("Passo: ") + (g_PassoRapido ? "rapido" : "normal") + " [F]   F5 salva a casa   F9 carrega");

    if (g_ModoDecoracao)
    {
        escreve("MODO DECORACAO [Tab sai]");
        escreve("Clique: pegar/soltar movel   Q/E: girar   Del: vender   Esc: cancelar");
        escreve("Loja: clique em um item do catalogo (a direita) ou teclas 0-9");
    }
    else
    {
        escreve("MODO JOGO [Tab decoracao]");
        escreve("Clique em movel: acoes   no chao: 'Vir aqui'   no personagem: seguir");
        escreve("Moedas: clique no carro vermelho na rua e escolha 'Dirigir'");
        std::string atividade = Personagem_Atividade();
        if (!atividade.empty())
            escreve("> " + atividade);
    }

    float pad = TextRendering_LineHeight(window);
    float cw  = TextRendering_CharWidth(window);
    float x   = -1.0f + pad / 10;
    size_t maior = 0;
    for (const std::string& l : linhas)
        maior = std::max(maior, l.size());

    UI_Comecar();
    UI_Retangulo(-1.0f, 1.0f - (linhas.size() + 0.3f) * pad, x + (maior + 1) * cw, 1.0f,
                 glm::vec3(0.86f, 0.89f, 0.94f));
    UI_Retangulo(1.0f - 13.5f * cw, 1.0f - 1.3f * pad, 1.0f, 1.0f, glm::vec3(0.86f, 0.89f, 0.94f)); // atrás do FPS
    UI_Terminar();

    for (size_t i = 0; i < linhas.size(); ++i)
        TextRendering_PrintString(window, linhas[i], x, 1.0f - (i + 1) * pad, 1.0f);
}

// Definimos o callback para impressão de erros da GLFW no terminal
void ErrorCallback(int error, const char* description)
{
    fprintf(stderr, "ERROR: GLFW: %s\n", description);
}

// Esta função recebe um vértice com coordenadas de modelo p_model e passa o
// mesmo por todos os sistemas de coordenadas armazenados nas matrizes model,
// view, e projection; e escreve na tela as matrizes e pontos resultantes
// dessas transformações.
void TextRendering_ShowModelViewProjection(
    GLFWwindow* window,
    glm::mat4 projection,
    glm::mat4 view,
    glm::mat4 model,
    glm::vec4 p_model
)
{
    if ( !g_ShowInfoText )
        return;

    glm::vec4 p_world = model*p_model;
    glm::vec4 p_camera = view*p_world;
    glm::vec4 p_clip = projection*p_camera;
    glm::vec4 p_ndc = p_clip / p_clip.w;

    float pad = TextRendering_LineHeight(window);

    TextRendering_PrintString(window, " Model matrix             Model     In World Coords.", -1.0f, 1.0f-pad, 1.0f);
    TextRendering_PrintMatrixVectorProduct(window, model, p_model, -1.0f, 1.0f-2*pad, 1.0f);

    TextRendering_PrintString(window, "                                        |  ", -1.0f, 1.0f-6*pad, 1.0f);
    TextRendering_PrintString(window, "                            .-----------'  ", -1.0f, 1.0f-7*pad, 1.0f);
    TextRendering_PrintString(window, "                            V              ", -1.0f, 1.0f-8*pad, 1.0f);

    TextRendering_PrintString(window, " View matrix              World     In Camera Coords.", -1.0f, 1.0f-9*pad, 1.0f);
    TextRendering_PrintMatrixVectorProduct(window, view, p_world, -1.0f, 1.0f-10*pad, 1.0f);

    TextRendering_PrintString(window, "                                        |  ", -1.0f, 1.0f-14*pad, 1.0f);
    TextRendering_PrintString(window, "                            .-----------'  ", -1.0f, 1.0f-15*pad, 1.0f);
    TextRendering_PrintString(window, "                            V              ", -1.0f, 1.0f-16*pad, 1.0f);

    TextRendering_PrintString(window, " Projection matrix        Camera                    In NDC", -1.0f, 1.0f-17*pad, 1.0f);
    TextRendering_PrintMatrixVectorProductDivW(window, projection, p_camera, -1.0f, 1.0f-18*pad, 1.0f);

    int width, height;
    glfwGetFramebufferSize(window, &width, &height);

    glm::vec2 a = glm::vec2(-1, -1);
    glm::vec2 b = glm::vec2(+1, +1);
    glm::vec2 p = glm::vec2( 0,  0);
    glm::vec2 q = glm::vec2(width, height);

    glm::mat4 viewport_mapping = Matrix(
        (q.x - p.x)/(b.x-a.x), 0.0f, 0.0f, (b.x*p.x - a.x*q.x)/(b.x-a.x),
        0.0f, (q.y - p.y)/(b.y-a.y), 0.0f, (b.y*p.y - a.y*q.y)/(b.y-a.y),
        0.0f , 0.0f , 1.0f , 0.0f ,
        0.0f , 0.0f , 0.0f , 1.0f
    );

    TextRendering_PrintString(window, "                                                       |  ", -1.0f, 1.0f-22*pad, 1.0f);
    TextRendering_PrintString(window, "                            .--------------------------'  ", -1.0f, 1.0f-23*pad, 1.0f);
    TextRendering_PrintString(window, "                            V                           ", -1.0f, 1.0f-24*pad, 1.0f);

    TextRendering_PrintString(window, " Viewport matrix           NDC      In Pixel Coords.", -1.0f, 1.0f-25*pad, 1.0f);
    TextRendering_PrintMatrixVectorProductMoreDigits(window, viewport_mapping, p_ndc, -1.0f, 1.0f-26*pad, 1.0f);
}

// Escrevemos na tela qual matriz de projeção está sendo utilizada.
void TextRendering_ShowProjection(GLFWwindow* window)
{
    if ( !g_ShowInfoText )
        return;

    float lineheight = TextRendering_LineHeight(window);
    float charwidth = TextRendering_CharWidth(window);

    if ( g_UsePerspectiveProjection )
        TextRendering_PrintString(window, "Perspective", 1.0f-13*charwidth, -1.0f+2*lineheight/10, 1.0f);
    else
        TextRendering_PrintString(window, "Orthographic", 1.0f-13*charwidth, -1.0f+2*lineheight/10, 1.0f);
}

// Escrevemos na tela o número de quadros renderizados por segundo (frames per
// second).
void TextRendering_ShowFramesPerSecond(GLFWwindow* window)
{
    if ( !g_ShowInfoText )
        return;

    // Variáveis estáticas (static) mantém seus valores entre chamadas
    // subsequentes da função!
    static float old_seconds = (float)glfwGetTime();
    static int   ellapsed_frames = 0;
    static char  buffer[20] = "?? fps";
    static int   numchars = 7;

    ellapsed_frames += 1;

    // Recuperamos o número de segundos que passou desde a execução do programa
    float seconds = (float)glfwGetTime();

    // Número de segundos desde o último cálculo do fps
    float ellapsed_seconds = seconds - old_seconds;

    if ( ellapsed_seconds > 1.0f )
    {
        numchars = snprintf(buffer, 20, "%.2f fps", ellapsed_frames / ellapsed_seconds);
    
        old_seconds = seconds;
        ellapsed_frames = 0;
    }

    float lineheight = TextRendering_LineHeight(window);
    float charwidth = TextRendering_CharWidth(window);

    TextRendering_PrintString(window, buffer, 1.0f-(numchars + 1)*charwidth, 1.0f-lineheight, 1.0f);
}

// Função para debugging: imprime no terminal todas informações de um modelo
// geométrico carregado de um arquivo ".obj".
// Veja: https://github.com/syoyo/tinyobjloader/blob/22883def8db9ef1f3ffb9b404318e7dd25fdbb51/loader_example.cc#L98
void PrintObjModelInfo(ObjModel* model)
{
  const tinyobj::attrib_t                & attrib    = model->attrib;
  const std::vector<tinyobj::shape_t>    & shapes    = model->shapes;
  const std::vector<tinyobj::material_t> & materials = model->materials;

  printf("# of vertices  : %d\n", (int)(attrib.vertices.size() / 3));
  printf("# of normals   : %d\n", (int)(attrib.normals.size() / 3));
  printf("# of texcoords : %d\n", (int)(attrib.texcoords.size() / 2));
  printf("# of shapes    : %d\n", (int)shapes.size());
  printf("# of materials : %d\n", (int)materials.size());

  for (size_t v = 0; v < attrib.vertices.size() / 3; v++) {
    printf("  v[%ld] = (%f, %f, %f)\n", static_cast<long>(v),
           static_cast<const double>(attrib.vertices[3 * v + 0]),
           static_cast<const double>(attrib.vertices[3 * v + 1]),
           static_cast<const double>(attrib.vertices[3 * v + 2]));
  }

  for (size_t v = 0; v < attrib.normals.size() / 3; v++) {
    printf("  n[%ld] = (%f, %f, %f)\n", static_cast<long>(v),
           static_cast<const double>(attrib.normals[3 * v + 0]),
           static_cast<const double>(attrib.normals[3 * v + 1]),
           static_cast<const double>(attrib.normals[3 * v + 2]));
  }

  for (size_t v = 0; v < attrib.texcoords.size() / 2; v++) {
    printf("  uv[%ld] = (%f, %f)\n", static_cast<long>(v),
           static_cast<const double>(attrib.texcoords[2 * v + 0]),
           static_cast<const double>(attrib.texcoords[2 * v + 1]));
  }

  // For each shape
  for (size_t i = 0; i < shapes.size(); i++) {
    printf("shape[%ld].name = %s\n", static_cast<long>(i),
           shapes[i].name.c_str());
    printf("Size of shape[%ld].indices: %lu\n", static_cast<long>(i),
           static_cast<unsigned long>(shapes[i].mesh.indices.size()));

    size_t index_offset = 0;

    assert(shapes[i].mesh.num_face_vertices.size() ==
           shapes[i].mesh.material_ids.size());

    printf("shape[%ld].num_faces: %lu\n", static_cast<long>(i),
           static_cast<unsigned long>(shapes[i].mesh.num_face_vertices.size()));

    // For each face
    for (size_t f = 0; f < shapes[i].mesh.num_face_vertices.size(); f++) {
      size_t fnum = shapes[i].mesh.num_face_vertices[f];

      printf("  face[%ld].fnum = %ld\n", static_cast<long>(f),
             static_cast<unsigned long>(fnum));

      // For each vertex in the face
      for (size_t v = 0; v < fnum; v++) {
        tinyobj::index_t idx = shapes[i].mesh.indices[index_offset + v];
        printf("    face[%ld].v[%ld].idx = %d/%d/%d\n", static_cast<long>(f),
               static_cast<long>(v), idx.vertex_index, idx.normal_index,
               idx.texcoord_index);
      }

      printf("  face[%ld].material_id = %d\n", static_cast<long>(f),
             shapes[i].mesh.material_ids[f]);

      index_offset += fnum;
    }

    printf("shape[%ld].num_tags: %lu\n", static_cast<long>(i),
           static_cast<unsigned long>(shapes[i].mesh.tags.size()));
    for (size_t t = 0; t < shapes[i].mesh.tags.size(); t++) {
      printf("  tag[%ld] = %s ", static_cast<long>(t),
             shapes[i].mesh.tags[t].name.c_str());
      printf(" ints: [");
      for (size_t j = 0; j < shapes[i].mesh.tags[t].intValues.size(); ++j) {
        printf("%ld", static_cast<long>(shapes[i].mesh.tags[t].intValues[j]));
        if (j < (shapes[i].mesh.tags[t].intValues.size() - 1)) {
          printf(", ");
        }
      }
      printf("]");

      printf(" floats: [");
      for (size_t j = 0; j < shapes[i].mesh.tags[t].floatValues.size(); ++j) {
        printf("%f", static_cast<const double>(
                         shapes[i].mesh.tags[t].floatValues[j]));
        if (j < (shapes[i].mesh.tags[t].floatValues.size() - 1)) {
          printf(", ");
        }
      }
      printf("]");

      printf(" strings: [");
      for (size_t j = 0; j < shapes[i].mesh.tags[t].stringValues.size(); ++j) {
        printf("%s", shapes[i].mesh.tags[t].stringValues[j].c_str());
        if (j < (shapes[i].mesh.tags[t].stringValues.size() - 1)) {
          printf(", ");
        }
      }
      printf("]");
      printf("\n");
    }
  }

  for (size_t i = 0; i < materials.size(); i++) {
    printf("material[%ld].name = %s\n", static_cast<long>(i),
           materials[i].name.c_str());
    printf("  material.Ka = (%f, %f ,%f)\n",
           static_cast<const double>(materials[i].ambient[0]),
           static_cast<const double>(materials[i].ambient[1]),
           static_cast<const double>(materials[i].ambient[2]));
    printf("  material.Kd = (%f, %f ,%f)\n",
           static_cast<const double>(materials[i].diffuse[0]),
           static_cast<const double>(materials[i].diffuse[1]),
           static_cast<const double>(materials[i].diffuse[2]));
    printf("  material.Ks = (%f, %f ,%f)\n",
           static_cast<const double>(materials[i].specular[0]),
           static_cast<const double>(materials[i].specular[1]),
           static_cast<const double>(materials[i].specular[2]));
    printf("  material.Tr = (%f, %f ,%f)\n",
           static_cast<const double>(materials[i].transmittance[0]),
           static_cast<const double>(materials[i].transmittance[1]),
           static_cast<const double>(materials[i].transmittance[2]));
    printf("  material.Ke = (%f, %f ,%f)\n",
           static_cast<const double>(materials[i].emission[0]),
           static_cast<const double>(materials[i].emission[1]),
           static_cast<const double>(materials[i].emission[2]));
    printf("  material.Ns = %f\n",
           static_cast<const double>(materials[i].shininess));
    printf("  material.Ni = %f\n", static_cast<const double>(materials[i].ior));
    printf("  material.dissolve = %f\n",
           static_cast<const double>(materials[i].dissolve));
    printf("  material.illum = %d\n", materials[i].illum);
    printf("  material.map_Ka = %s\n", materials[i].ambient_texname.c_str());
    printf("  material.map_Kd = %s\n", materials[i].diffuse_texname.c_str());
    printf("  material.map_Ks = %s\n", materials[i].specular_texname.c_str());
    printf("  material.map_Ns = %s\n",
           materials[i].specular_highlight_texname.c_str());
    printf("  material.map_bump = %s\n", materials[i].bump_texname.c_str());
    printf("  material.map_d = %s\n", materials[i].alpha_texname.c_str());
    printf("  material.disp = %s\n", materials[i].displacement_texname.c_str());
    printf("  <<PBR>>\n");
    printf("  material.Pr     = %f\n", materials[i].roughness);
    printf("  material.Pm     = %f\n", materials[i].metallic);
    printf("  material.Ps     = %f\n", materials[i].sheen);
    printf("  material.Pc     = %f\n", materials[i].clearcoat_thickness);
    printf("  material.Pcr    = %f\n", materials[i].clearcoat_thickness);
    printf("  material.aniso  = %f\n", materials[i].anisotropy);
    printf("  material.anisor = %f\n", materials[i].anisotropy_rotation);
    printf("  material.map_Ke = %s\n", materials[i].emissive_texname.c_str());
    printf("  material.map_Pr = %s\n", materials[i].roughness_texname.c_str());
    printf("  material.map_Pm = %s\n", materials[i].metallic_texname.c_str());
    printf("  material.map_Ps = %s\n", materials[i].sheen_texname.c_str());
    printf("  material.norm   = %s\n", materials[i].normal_texname.c_str());
    std::map<std::string, std::string>::const_iterator it(
        materials[i].unknown_parameter.begin());
    std::map<std::string, std::string>::const_iterator itEnd(
        materials[i].unknown_parameter.end());

    for (; it != itEnd; it++) {
      printf("  material.%s = %s\n", it->first.c_str(), it->second.c_str());
    }
    printf("\n");
  }
}

// set makeprg=cd\ ..\ &&\ make\ run\ >/dev/null
// vim: set spell spelllang=pt_br :

