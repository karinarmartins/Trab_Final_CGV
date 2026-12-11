#!/usr/bin/env python3
"""Prepara as texturas dos carros e objetos da corrida (evento bônus).

Entrada: pasta com os mapas de cor ("*_Color.jpg") baixados do ambientCG
(https://ambientcg.com, todas CC0), versão 1K-JPG. Veja data/FONTES.txt.

Saída: data/textures/corrida/<nome>.png
(as camadas do array da corrida, que também são usadas no cenário da casa)

Cada imagem vira um mapa de detalhe em tons de cinza, "tingível": no shader
(shader_fragment.glsl) a cor do objeto é multiplicada por 2 * textura. Por
isso a média de cada mapa é 0.5 no espaço LINEAR (a GPU converte de sRGB), e
o contraste é limitado para a cor do objeto continuar reconhecível.

Exceção: camadas com desvio None (a pizza) ficam COLORIDAS, como na foto.

Se o arquivo de um asset não estiver na pasta de entrada mas a imagem
pronta já existir em data/textures/corrida/, ela é mantida (assim dá para
acrescentar texturas novas sem baixar todas de novo).

Todas as camadas ficam do mesmo tamanho da imagem da pista
(estrada_3faixas.png), porque são carregadas juntas em um único texture
array (GL_TEXTURE_2D_ARRAY). Uma imagem quadrada guardada em 376 x 512 é
"desesticada" pelo shader, que usa coordenadas em metros nos dois eixos.

Uso:  python3 tools/preparar_texturas_corrida.py <pasta_com_os_jpg>
"""
import os
import sys

import numpy as np
from PIL import Image

RAIZ = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PISTA = os.path.join(RAIZ, "data", "textures", "estrada_3faixas.png")
SAIDA = os.path.join(RAIZ, "data", "textures", "corrida")

# nome de saída -> (asset do ambientCG, desvio padrão desejado no espaço linear)
TEXTURAS = {
    "lataria":         ("PaintedMetal004",  0.035), # pintura com riscos leves (contraste baixo)
    "borracha":        ("Rubber004",        0.12),  # pneus
    "plastico":        ("Plastic010",       0.08),  # cones, para-choques, chassi
    "madeira_pintada": ("PaintedWood009C",  0.12),  # barreiras listradas
    "telha":           ("RoofingTiles014A", 0.18),  # telhado das casinhas
    "concreto":        ("Concrete034",      0.10),  # meio-fio
    "aco":             ("Metal055A",        0.12),  # postes, pés das barreiras
    # Cenário (vizinhança da casa e beira da estrada da corrida)
    "reboco":          ("Plaster001",       0.06),  # paredes das casas (cor da fachada)
    "tabuas":          ("Planks023A",       0.14),  # cercas, revestimento de madeira, bancos
    "casca":           ("Bark014",          0.16),  # troncos das árvores
    "folhagem":        ("Moss002",          0.16),  # copas das árvores, arbustos, cercas vivas
    "rocha":           ("Rock058",          0.14),  # pedras do jardim e da beira da estrada
    # Lixo e comida
    "papelao":         ("Cardboard004",     0.08),  # caixa de pizza (lixo)
    "pizza":           ("Pizza002",         None),  # fatia de pizza na mão (colorida)
}


def srgb_para_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def linear_para_srgb(c):
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def preparar(arquivo, tamanho, desvio):
    img = Image.open(arquivo).convert("RGB").resize(tamanho, Image.LANCZOS)
    if desvio is None:
        return img  # camada colorida
    rgb = srgb_para_linear(np.asarray(img, dtype=np.float64) / 255.0)
    lum = rgb @ np.array([0.2126, 0.7152, 0.0722])  # luminância (linear)

    # Média 0.5 e contraste controlado
    lum = (lum - lum.mean()) / max(lum.std(), 1e-6) * desvio + 0.5
    lum = np.clip(lum, 0.0, 1.0)

    srgb = np.round(linear_para_srgb(lum) * 255.0).astype(np.uint8)
    return Image.fromarray(np.stack([srgb] * 3, axis=-1), "RGB")


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(1)
    entrada = sys.argv[1]
    tamanho = Image.open(PISTA).size  # (largura, altura) das camadas do array
    os.makedirs(SAIDA, exist_ok=True)

    for nome, (asset, desvio) in TEXTURAS.items():
        candidatos = [os.path.join(dp, f) for dp, _, fs in os.walk(entrada) for f in fs
                      if f.startswith(asset + "_") and f.endswith("_Color.jpg")]
        destino = os.path.join(SAIDA, nome + ".png")
        if not candidatos:
            if os.path.exists(destino):
                print(f"{asset:18s}    (mantida: {os.path.relpath(destino, RAIZ)})")
                continue
            print("FALTANDO:", asset)
            sys.exit(1)
        preparar(candidatos[0], tamanho, desvio).save(destino, optimize=True)
        print(f"{asset:18s} -> {os.path.relpath(destino, RAIZ)}")


if __name__ == "__main__":
    main()
