#ifndef _CORRIDA_H
#define _CORRIDA_H

// Evento bônus: corrida de carro.
//
// O carro do personagem fica estacionado na rua em frente à casa. Ao clicar
// nele e escolher "Dirigir (evento bonus)", o personagem anda até a porta do
// motorista e o evento começa: o jogo troca de cena para uma estrada infinita
// de 3 faixas, onde o jogador desvia de obstáculos e pega moedas.
//
//   - A/D ou setas esquerda/direita: muda de faixa (movimento lateral)
//   - W/S ou setas cima/baixo:       acelera / freia
//   - Esc:                           encerra o evento (e depois volta para casa)
//
// Cenários: tarde de sol, entardecer, noite (faróis e postes acesos), chuva
// (pista escorregadia), neblina e hora do rush (trânsito). A hora do relógio
// da casa decide se a corrida é de noite ou no entardecer; de dia o clima é
// sorteado. Na contagem regressiva, as teclas 1 a 6 trocam o cenário. Os
// cenários difíceis pagam um bônus sobre as moedas.
//
// Empurrar destroços custa força: o atrito de cada objeto arrastado freia o
// carro e o motor (de potência limitada) só mantém uma velocidade menor. Com
// muito entulho na frente os pneus patinam e o carro para.
//
// O evento dura TEMPO_EVENTO segundos ou até o carro bater 3 vezes. A
// velocidade aumenta com o tempo. No fim, o personagem ganha Diversão e um
// bônus de Humor (maiores quanto mais moedas foram coletadas).
//
// Elementos de Computação Gráfica usados:
//   - Testes de intersecção: carro x obstáculo (AABB x AABB) e
//     moeda x carro (esfera x AABB).
//   - Física dos obstáculos arremessados (corpo rígido simplificado):
//     gravidade, quique e atrito no chão, colisão entre obstáculos com troca
//     de impulso conforme as massas (reação em cadeia) e o carro empurrando
//     os destroços (e sendo freado pelos pesados).
//   - Animações baseadas em delta t: carro, rodas, moedas girando, carros
//     lentos, obstáculos voando após a batida.
//   - Câmera look-at de perseguição; durante a contagem regressiva a câmera
//     percorre uma curva de Bézier cúbica até ficar atrás do carro.
//   - Modelos hierárquicos (carro: carroceria -> rodas -> calotas).
//   - Instâncias: estrada, árvores, postes e casas são as mesmas peças
//     desenhadas várias vezes com matrizes de modelagem diferentes.
//   - Neblina (fog) no fragment shader para esconder o fim da estrada.

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

struct GLFWwindow;

// true enquanto o evento está acontecendo (a casa não é desenhada).
bool Corrida_Ativa();

// Começa o evento (chamada quando o personagem entra no carro).
void Corrida_Iniciar();

// Movimento do carro, geração da estrada, colisões e câmera (baseado em dt).
void Corrida_Atualizar(GLFWwindow* window, float dt);

// Teclas de "um toque" (Esc, Enter, Espaço).
void Corrida_Tecla(int key);

// Câmera e céu do evento
glm::mat4 Corrida_MatrizView();
glm::vec3 Corrida_CorCeu();

// Sombras na corrida (veja sombras.h): direção do sol do cenário e o ponto
// em volta do qual o mapa de sombra é feito
glm::vec3 Corrida_DirecaoLuz();

// Céu do cenário atual (o mesmo domo de panoramas da casa, veja cena.h)
struct ParametrosCeu;
ParametrosCeu Corrida_ParametrosCeu();
glm::vec3 Corrida_FocoSombra();

// Desenha a estrada, os obstáculos, as moedas e o carro. Deve ser chamada
// depois de glUseProgram() e de enviar view/projection.
void Corrida_Desenhar();

// Placar, contagem regressiva e tela de resultado (2D, por cima da cena).
void Corrida_DesenharHUD(GLFWwindow* window);

// Modelo hierárquico do carro, em coordenadas locais: base no chão (y = 0),
// centrado em x = z = 0, frente virada para +z, 1.8 m x 1.45 m x 4.1 m.
//   giro_rodas: ângulo (radianos) das rodas girando
//   volante:    ângulo das rodas dianteiras (curva)
//   freio:      lanternas traseiras acesas
//   seta:       pisca-pisca (-1 = lado -x do modelo, 1 = lado +x, 0 = desligado)
// Usado na corrida e também para o carro estacionado na frente da casa.
void Corrida_DesenharCarro(const glm::mat4& M, glm::vec3 cor, float giro_rodas, float volante, bool freio, int seta = 0);

// Cor do carro do personagem (vermelho), igual na casa e na corrida.
static const glm::vec3 COR_CARRO_JOGADOR(0.80f, 0.10f, 0.08f);

#endif // _CORRIDA_H
