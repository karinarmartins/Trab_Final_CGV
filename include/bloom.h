#ifndef _BLOOM_H
#define _BLOOM_H

// Bloom: as luzes fortes (faróis, postes, janelas acesas, faíscas) "vazam"
// um brilho em volta, como numa câmera de verdade.
//
// A cena é renderizada num framebuffer próprio, com cores de ponto flutuante
// (R11F_G11F_B10F, que guarda valores acima de 1) e antisserrilhado (MSAA).
// Depois:
//   1. o MSAA é resolvido numa textura;
//   2. só o que passa de um limiar de brilho é copiado (meia resolução);
//   3. essa imagem é desfocada com um filtro gaussiano separável
//      (horizontal e depois vertical, duas vezes);
//   4. a cena e o brilho desfocado são somados na tela.
// A interface 2D é desenhada depois, direto na tela, sem bloom.

#include <glad/glad.h>

// Liga/desliga (tecla B)
extern bool g_BloomLigado;

void Bloom_Inicializar(int largura, int altura);
void Bloom_Redimensionar(int largura, int altura);

// (Re)carrega os shaders (shader_tela_vertex.glsl e shader_bloom_fragment.glsl)
void Bloom_CarregarShaders();

// Antes de desenhar a cena: passa a desenhar no framebuffer do bloom (ou na
// tela, se o bloom está desligado).
void Bloom_ComecarCena();
// Depois da cena (antes da interface): aplica o bloom e põe o resultado na
// tela. Volta com o programa principal (g_GpuProgramID) em uso.
void Bloom_TerminarCena();

// Censura (como no The Sims): um mosaico de blocos de pixels em um disco da
// tela, por cima da personagem no banho e no vaso. Ligue antes de
// Bloom_ComecarCena (com ela ligada a cena passa pelo pós-processamento
// mesmo com o bloom desligado) e diga onde, em pixels, antes de
// Bloom_TerminarCena.
void Bloom_Censurar(bool ativa);
void Bloom_RegiaoCensura(float centro_x, float centro_y, float raio);

// Framebuffer onde a cena está sendo desenhada (para o passo de sombra
// voltar para ele)
GLuint Bloom_FramebufferCena();

#endif // _BLOOM_H
