#ifndef _CENARIO_H
#define _CENARIO_H

// Objetos de cenário (modelos hierárquicos feitos de caixas e esferas, com
// as texturas do texture array tingidas pela cor de cada objeto). Usados em
// volta da casa (cena.cpp) e na beira da estrada da corrida (corrida.cpp).
//
// Todos recebem a matriz de modelagem M do objeto: base no chão (y = 0),
// centrado em x = z = 0 e com a "frente" virada para +z (como os móveis).

#include <glm/vec3.hpp>
#include <glm/mat4x4.hpp>

// true = noite: parte das janelas das casas aparece acesa. Definido por
// quem desenha (a casa usa o relógio do jogo; a corrida é sempre de dia).
extern bool g_CenarioNoite;

enum ParedeCasa { PAREDE_REBOCO, PAREDE_TIJOLO, PAREDE_TABUAS };

struct EstiloCasa
{
    float      largura;      // x (metros)
    float      profundidade; // z
    int        andares;      // 1 ou 2
    ParedeCasa parede;
    glm::vec3  cor_parede;   // sRGB (não usada no tijolo)
    glm::vec3  cor_telhado;
    glm::vec3  cor_porta;
    bool       garagem;      // porta de garagem ao lado da porta
    bool       chamine;
};

// Casa com telhado de duas águas, porta, janelas (com moldura) e, se
// pedido, garagem e chaminé. detalhes = false (casa longe da câmera):
// janelas sem moldura, para desenhar menos peças.
void Cenario_Casa(const glm::mat4& M, const EstiloCasa& e, bool detalhes = true);

// Meia largura (x), altura e meia profundidade (z) ocupadas pela casa
glm::vec3 Cenario_TamanhoCasa(const EstiloCasa& e);

// Árvore 3D: tronco + copa (tipo 0 = copa redonda, 1 = pinheiro).
// "semente" (0 a 1) varia a forma e o tom de verde.
void Cenario_Arvore(const glm::mat4& M, float altura, int tipo, float semente);

void Cenario_Arbusto(const glm::mat4& M, float tamanho, float semente);
void Cenario_Sebe(const glm::mat4& M, float comprimento, float altura); // cerca viva ao longo de x (de 0 a comprimento)
// Cerca branca ao longo de x (de 0 a comprimento). ripas = false (longe da
// câmera): só mourões e travessas.
void Cenario_Cerca(const glm::mat4& M, float comprimento, bool ripas = true);
void Cenario_Pedra(const glm::mat4& M, float tamanho, float semente);
void Cenario_CaixaCorreio(const glm::mat4& M, glm::vec3 cor);
void Cenario_Banco(const glm::mat4& M);
void Cenario_Hidrante(const glm::mat4& M);
void Cenario_Lixeira(const glm::mat4& M);
void Cenario_Canteiro(const glm::mat4& M, float largura, float profundidade, float semente);
void Cenario_Outdoor(const glm::mat4& M, glm::vec3 cor_fundo, glm::vec3 cor_destaque);

#endif // _CENARIO_H
