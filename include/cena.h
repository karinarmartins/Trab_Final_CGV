#ifndef _CENA_H
#define _CENA_H

// Cena do jogo: a casa (piso, paredes, portas), o jardim e a lista de móveis.
//
// Cada móvel é composto de várias partes (ex: mesa = tampo + 4 pernas), mas é
// guardado como uma única posição + rotação. Assim, para mover ou girar um
// móvel no modo decoração basta alterar "posicao" ou "rotacao_y" dele em
// g_Moveis; todas as partes acompanham.

#include <vector>
#include <glm/vec3.hpp>
#include <glm/mat4x4.hpp>
#include <glad/glad.h>

#include "collisions.h"

enum TipoMovel
{
    MESA,
    CADEIRA,
    SOFA,
    CAMA,
    GELADEIRA,
    BALCAO,
    VASO_SANITARIO,
    PIA,
    LUMINARIA,  // a esfera no topo é a fonte de luz da lâmpada
    ESTATUA,    // coelho (malha complexa) em cima da mesa
    TELEVISAO,
    CARRO,      // carro do personagem, estacionado na rua (evento bônus)
    NUM_TIPOS_MOVEL
};

struct Movel
{
    TipoMovel tipo;
    glm::vec3 posicao;   // posição da base do móvel (y = 0 no chão)
    float     rotacao_y; // rotação em torno do eixo Y, em radianos
};

// Materiais. DEVEM ter os mesmos valores dos #define em shader_vertex.glsl e
// shader_fragment.glsl.
enum Material
{
    MAT_PISO_MADEIRA   = 0,
    MAT_PISO_AZULEJO   = 1,
    MAT_PAREDE_INTERNA = 2,
    MAT_PAREDE_TIJOLO  = 3,
    MAT_MADEIRA        = 4,
    MAT_TECIDO         = 5,
    MAT_TECIDO_CLARO   = 6,
    MAT_CERAMICA       = 7,
    MAT_METAL          = 8,
    MAT_GRAMA          = 9,
    MAT_ESTATUA        = 10,
    MAT_LAMPADA        = 11,
    MAT_PELE           = 12,
    MAT_CAMISA         = 13,
    MAT_CALCA          = 14,
    MAT_UI             = 15, // cor sólida (menus 2D, marcador no chão)
    MAT_PEDRA          = 16, // calçada
    MAT_FOLHAGEM       = 17, // árvores e arbustos (billboards)
    MAT_TELA           = 18, // tela da televisão
<<<<<<< refs/remotes/origin/evento_carro
    MAT_ASFALTO        = 19, // rua (textura procedural)
    MAT_FAIXA          = 20, // tinta branca das faixas da rua
    MAT_LATARIA        = 21, // pintura brilhante do carro (cor em base_color)
    MAT_MOEDA          = 22, // moedas douradas do evento bônus
    MAT_PINTURA        = 23, // cor sólida com iluminação (cor em base_color)
=======
    MAT_SOMBRA         = 19, // sombra de contato (disco semitransparente no chão)
    MAT_PLANTA         = 20, // folhas dos vasos de planta
    MAT_CABELO         = 21, // cabelo do personagem
    MAT_OLHO           = 22, // olhos da personagem (textura)
    MAT_SAPATO         = 23, // sandálias da personagem (textura)
    MAT_VESTIDO        = 24, // vestido da personagem (textura)
    MAT_ASFALTO        = 25, // rua (textura procedural)
    MAT_FAIXA          = 26, // tinta branca das faixas da rua
    MAT_LATARIA        = 27, // pintura brilhante do carro (cor em base_color)
    MAT_MOEDA          = 28, // moedas douradas do evento bônus
    MAT_PINTURA        = 29, // cor sólida com iluminação (cor em base_color)
    MAT_PISTA          = 30, // pista de 3 faixas da corrida (textura com as faixas pintadas)
    // Corrida: detalhes de textura (camadas do texture array) multiplicados
    // pela cor em base_color
    MAT_PNEU           = 31, // borracha
    MAT_PLASTICO       = 32, // cones, para-choques, chassi
    MAT_MADEIRA_PINTADA = 33, // barreiras listradas
    MAT_TELHA          = 34, // telhado das casinhas
    MAT_CONCRETO       = 35, // meio-fio
    MAT_ACO            = 36, // postes, pés das barreiras
    MAT_VIDRO          = 37, // vidros (cor em base_color, sem textura, bem brilhante)
>>>>>>> local
};

// Lista de todos os móveis da casa. Pode ser alterada em tempo de execução.
extern std::vector<Movel> g_Moveis;

// Móvel destacado na tela (modo decoração): índice em g_Moveis ou -1.
// Fica verde se a posição é válida e vermelho se não é.
extern int  g_MovelDestacado;
extern bool g_DestaqueValido;

// Paredes "recortadas" (como no The Sims): as paredes entre a câmera e o
// centro da casa são desenhadas baixas, para dar para ver dentro dos cômodos.
// A colisão continua usando a altura real. Tecla V liga/desliga.
extern bool g_ParedesRecortadas;

// Estado dos aparelhos (alterados pelas ações do personagem)
extern bool g_LampadaLigada;
extern bool g_TVLigada;

// Informa a posição da câmera do quadro atual (usada no recorte das paredes).
void Cena_DefinirPosicaoCamera(glm::vec3 posicao);

// Monta a casa, o jardim e a disposição inicial dos móveis.
void Cena_Inicializar();

// Animações da cena baseadas em delta t: portas abrem quando o personagem
// chega perto e fecham quando ele se afasta; imagem da TV.
void Cena_Atualizar(float dt, glm::vec3 posicao_personagem);

// Envia as luzes (ciclo do dia) para a GPU e desenha casa, jardim e móveis.
// Deve ser chamada depois de glUseProgram() e de enviar view/projection.
void Cena_Desenhar();

// Cor do céu na hora atual do jogo (usada no glClearColor).
glm::vec3 Cena_CorCeu();

// Posição (no mundo) da lâmpada da luminária, usada como fonte de luz pontual.
glm::vec3 Cena_PosicaoLampada();

// --- Interação do personagem com os móveis -----------------------------------

struct InfoInteracao
{
    glm::vec3 aproximacao; // ponto do chão onde o personagem para antes de usar
    glm::vec3 pose;        // posição do personagem durante o uso (ex: deitado)
    float     rotacao;     // direção do personagem durante o uso
};

// Pontos de interação (no mundo) do móvel de índice "indice".
InfoInteracao Cena_InfoInteracao(int indice);

// --- Colisão -----------------------------------------------------------------

// Caixa de colisão (no mundo) de um móvel, já considerando posição e rotação.
AABB Cena_AABBDoMovel(const Movel& m);

// true se a esfera colide com alguma parede, planta ou móvel. O móvel de
// índice "ignorar" (ou -1) não é testado. Estátuas não contam como obstáculo.
bool Cena_EsferaColide(glm::vec3 centro, float raio, int ignorar);

// true se o móvel de índice "indice" pode ficar onde está: dentro da casa e
// sem sobrepor paredes nem outros móveis.
bool Cena_PosicaoValida(int indice);

// Altura do topo do móvel mais alto embaixo do ponto (x, z), ou 0 (chão).
// Usada para apoiar a estátua em cima de mesas, balcões etc.
float Cena_AlturaApoio(float x, float z, int ignorar);

// Raio do mouse x cena. Retorna o índice do móvel atingido (ou -1). Paredes
// na frente do móvel bloqueiam a seleção.
int Cena_MovelAtingido(const Raio& r);

// Distância ao longo do raio até a primeira parede (ou max_dist se nenhuma).
// Usada para a câmera do personagem não ficar atrás de paredes.
float Cena_DistanciaAteParede(const Raio& r, float max_dist);

// --- Desenho (usado também pelo personagem e pela interface) ------------------

void Cena_DesenharCaixa(const glm::mat4& base, int material, glm::vec3 min, glm::vec3 max);
void Cena_DesenharObjeto(const char* nome, const glm::mat4& model, int material);

// ---------------------------------------------------------------------------
// Definidos em main.cpp e usados pela cena.
void DrawVirtualObject(const char* object_name);
void GetVirtualObjectBBox(const char* object_name, glm::vec3& bbox_min, glm::vec3& bbox_max);

extern GLint g_model_uniform;
extern GLint g_object_id_uniform;
extern GLint g_object_scale_uniform;
extern GLint g_sun_direction_uniform;
extern GLint g_sun_color_uniform;
extern GLint g_ambient_color_uniform;
extern GLint g_lamp_position_uniform;
extern GLint g_lamp_color_uniform;
extern GLint g_highlight_uniform;
extern GLint g_time_uniform;
extern GLint g_tv_on_uniform;
extern GLint g_base_color_uniform; // cor de MAT_LATARIA e MAT_PINTURA
extern GLint g_fog_uniform;        // neblina: rgb = cor, a = densidade (0 = sem)

#endif // _CENA_H
