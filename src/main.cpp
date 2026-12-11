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
#include "particulas.h"
#include "bloom.h"
#include "recursos.h" // modelos, texturas e shaders (código base da disciplina)

// Declaração de funções definidas neste arquivo, depois de main(). (As de
// carregamento de modelos, texturas e shaders estão em recursos.h.)
void LoadShadersFromFiles(); // Carrega os shaders de vértice e fragmento, criando um programa de GPU
void DesenharCeu(const glm::mat4& view, const glm::mat4& projection, const ParametrosCeu& c); // Domo do céu
void EnviarCeuParaReflexos(const ParametrosCeu& c); // o mesmo céu nos reflexos (shader principal)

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
       g_ceu_giros_uniform, g_ceu_horizonte_uniform, g_ceu_nevoa_uniform;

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

    // Bloom (pós-processamento das luzes fortes, veja bloom.h)
    {
        int largura_fb, altura_fb;
        glfwGetFramebufferSize(window, &largura_fb, &altura_fb);
        Bloom_Inicializar(largura_fb, altura_fb);
    }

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

    // Quadrado usado pelas partículas (billboards, veja particulas.h)
    ObjModel planemodel("../../data/plane.obj");
    ComputeNormals(&planemodel);
    BuildTrianglesAndAddToVirtualScene(&planemodel);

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
        Particulas_Atualizar(dt);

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

        // A cena vai para o framebuffer do bloom (veja bloom.h). No banho e no
        // vaso, a personagem aparece censurada (mosaico, como no The Sims).
        glm::vec3 centro_privado;
        bool privado = !corrida && Personagem_MomentoPrivado(centro_privado);
        Bloom_Censurar(privado);
        Bloom_ComecarCena();

        // "Pintamos" todos os pixels do framebuffer com a cor definida acima,
        // e também resetamos todos os pixels do Z-buffer (depth buffer).
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // Pedimos para a GPU utilizar o programa de GPU criado acima (contendo
        // os shaders de vértice e fragmentos).
        glUseProgram(g_GpuProgramID);

        // Na cena, as luzes (faróis, postes, janelas: MAT_UI) brilham mais
        // que o branco, para o bloom saber o que é luz. A interface volta a 1
        // (veja UI_Comecar).
        glUniform1f(glGetUniformLocation(g_GpuProgramID, "emissao_hdr"), 2.4f);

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
            ParametrosCeu ceu = Corrida_ParametrosCeu();
            DesenharCeu(view, projection, ceu);
            EnviarCeuParaReflexos(ceu);
            Corrida_Desenhar();
            Particulas_Desenhar(view);
            Bloom_TerminarCena();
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
            ParametrosCeu ceu = Cena_ParametrosCeu();
            if (g_UsePerspectiveProjection)
                DesenharCeu(view, projection, ceu);
            EnviarCeuParaReflexos(ceu);

            // Desenhamos a casa, os móveis e o personagem, e a vida em volta
            // (carros na rua e pássaros)
            Cena_Desenhar();
            Ambiente_Desenhar();
            Personagem_Desenhar();
            Particulas_Desenhar(view); // água do chuveiro, vapor da panela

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

            // Região da censura: o centro do corpo e um ponto 0.7 m ao lado
            // (na direção "direita" da câmera) vão para a tela; a distância
            // entre eles é o raio do disco, em pixels
            if (privado)
            {
                int largura_fb, altura_fb;
                glfwGetFramebufferSize(window, &largura_fb, &altura_fb);
                glm::mat4 pv = projection * view;
                glm::vec3 direita(view[0][0], view[1][0], view[2][0]);
                auto na_tela = [&](glm::vec3 p) {
                    glm::vec4 c = pv * glm::vec4(p, 1.0f);
                    return glm::vec2((c.x / c.w * 0.5f + 0.5f) * largura_fb, (c.y / c.w * 0.5f + 0.5f) * altura_fb);
                };
                glm::vec2 centro = na_tela(centro_privado);
                float raio = glm::length(na_tela(centro_privado + 0.7f * direita) - centro);
                Bloom_RegiaoCensura(centro.x, centro.y, std::max(24.0f, raio));
            }

            // Fim da cena: bloom e resultado na tela. Daqui para baixo, só
            // interface 2D.
            Bloom_TerminarCena();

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
    glUniform1i(glGetUniformLocation(g_GpuProgramID, "TexturasCeu"), UNIDADE_CEU); // reflexos
    Sombras_BuscarUniforms(g_GpuProgramID);
    Bloom_CarregarShaders();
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
    g_ceu_nevoa_uniform      = glGetUniformLocation(g_CeuProgramID, "nevoa");
    glUseProgram(g_CeuProgramID);
    glUniform1i(glGetUniformLocation(g_CeuProgramID, "TexturasCeu"), UNIDADE_CEU);
    glUseProgram(0);
}

// Céu da casa: esfera unitária ("the_sphere") em volta da câmera, com os
// panoramas de dia, entardecer e noite misturados conforme a altura do sol.
// Técnica de skybox: a matriz view vai sem a translação (o céu acompanha a
// câmera) e o shader põe o domo na profundidade máxima. Desenhado antes da
// cena, sem escrever no Z-buffer.
void DesenharCeu(const glm::mat4& view, const glm::mat4& projection, const ParametrosCeu& c)
{
    glm::mat4 rotacao = view;
    rotacao[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f); // tira a translação da câmera
    glm::vec3 horizonte = c.horizonte;

    glUseProgram(g_CeuProgramID);
    glUniformMatrix4fv(g_ceu_view_uniform, 1, GL_FALSE, glm::value_ptr(rotacao));
    glUniformMatrix4fv(g_ceu_projection_uniform, 1, GL_FALSE, glm::value_ptr(projection));
    glUniform3f(g_ceu_pesos_uniform, c.pesos.x, c.pesos.y, c.pesos.z);
    glUniform3f(g_ceu_giros_uniform, c.giros.x, c.giros.y, c.giros.z);
    glUniform3f(g_ceu_horizonte_uniform, horizonte.r, horizonte.g, horizonte.b);
    glUniform1f(g_ceu_nevoa_uniform, c.nevoa);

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

// O céu também aparece refletido na lataria dos carros, nos vidros e na
// pista molhada: o shader principal lê os mesmos panoramas (veja CorDoCeu
// em shader_fragment.glsl).
void EnviarCeuParaReflexos(const ParametrosCeu& c)
{
    glUniform3f(glGetUniformLocation(g_GpuProgramID, "ceu_pesos"), c.pesos.x, c.pesos.y, c.pesos.z);
    glUniform3f(glGetUniformLocation(g_GpuProgramID, "ceu_giros"), c.giros.x, c.giros.y, c.giros.z);
    glUniform3f(glGetUniformLocation(g_GpuProgramID, "ceu_horizonte"), c.horizonte.r, c.horizonte.g, c.horizonte.b);
    glUniform1f(glGetUniformLocation(g_GpuProgramID, "ceu_nevoa"), c.nevoa);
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
    Bloom_Redimensionar(width, height);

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

    // B: liga/desliga o bloom (brilho das luzes)
    if (key == GLFW_KEY_B)
        g_BloomLigado = !g_BloomLigado;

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
            "   Sombras: " + (g_SombrasLigadas ? "sim" : "nao") + " [G]   Bloom: " + (g_BloomLigado ? "sim" : "nao") + " [B]");
    escreve(std::string("Passo: ") + (g_PassoRapido ? "rapido" : "normal") + " [F]   Tempo: T   F5 salva a casa   F9 carrega");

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

// set makeprg=cd\ ..\ &&\ make\ run\ >/dev/null
// vim: set spell spelllang=pt_br :

