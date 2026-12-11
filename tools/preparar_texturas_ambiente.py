#!/usr/bin/env python3
"""Prepara as texturas do ambiente da casa (céu e pássaros).

Entrada: pasta com os arquivos baixados do ambientCG (https://ambientcg.com,
todos CC0; veja data/FONTES.txt):
  - DaySkyHDRI063B_2K_TONEMAPPED.jpg      (céu de dia, com nuvens)
  - EveningSkyHDRI046A_2K_TONEMAPPED.jpg  (entardecer)
  - NightSkyHDRI001_2K_TONEMAPPED.jpg     (noite estrelada)
  - Fabric084_1K-JPG_Color.jpg            (pelúcia -> "penugem" dos pássaros)

Saída:
  - data/textures/ceu/{dia,entardecer,noite}.jpg
      Metade de cima de cada panorama equiretangular (do horizonte ao
      zênite), 2048 x 512. Carregadas juntas em um texture array e
      desenhadas no domo do céu (shader_ceu_fragment.glsl).
  - data/textures/corrida/penugem.png
      Mapa de detalhe em tons de cinza (média 0.5 no espaço linear), do
      tamanho das camadas do array da corrida (como as outras camadas de
      tools/preparar_texturas_corrida.py).

Também imprime a coordenada u (0 a 1) do sol pintado em cada panorama, que
vai em U_SOL_* no shader do céu para alinhar o sol da imagem com o da cena.

Uso:  python3 tools/preparar_texturas_ambiente.py <pasta_com_os_arquivos>
"""
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

RAIZ = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PISTA = os.path.join(RAIZ, "data", "textures", "estrada_3faixas.png")

CEUS = {
    "dia":        "DaySkyHDRI063B_2K_TONEMAPPED.jpg",
    "entardecer": "EveningSkyHDRI046A_2K_TONEMAPPED.jpg",
    "noite":      "NightSkyHDRI001_2K_TONEMAPPED.jpg",
}


def achar(entrada, nome):
    for dp, _, fs in os.walk(entrada):
        if nome in fs:
            return os.path.join(dp, nome)
    print("FALTANDO:", nome)
    sys.exit(1)


def srgb_para_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def linear_para_srgb(c):
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(1)
    entrada = sys.argv[1]

    pasta_ceu = os.path.join(RAIZ, "data", "textures", "ceu")
    os.makedirs(pasta_ceu, exist_ok=True)
    for nome, arquivo in CEUS.items():
        img = Image.open(achar(entrada, arquivo)).convert("RGB")
        w, h = img.size
        ceu = img.crop((0, 0, w, h // 2)).resize((2048, 512), Image.LANCZOS)
        destino = os.path.join(pasta_ceu, nome + ".jpg")
        ceu.save(destino, quality=92)

        # Sol: região mais clara (imagem borrada, para não pegar uma nuvem
        # pequena muito branca)
        lum = np.asarray(ceu.convert("L").filter(ImageFilter.GaussianBlur(12)), dtype=np.float64)
        y, x = np.unravel_index(np.argmax(lum), lum.shape)
        print(f"{nome:11s} -> {os.path.relpath(destino, RAIZ)}   sol em u = {x / 2048:.3f} "
              f"(elevação {90 * (1 - y / 512):.0f} graus)")

    # Penugem dos pássaros: mesmo processo das camadas da corrida
    tamanho = Image.open(PISTA).size
    img = Image.open(achar(entrada, "Fabric084_1K-JPG_Color.jpg")).convert("RGB").resize(tamanho, Image.LANCZOS)
    rgb = srgb_para_linear(np.asarray(img, dtype=np.float64) / 255.0)
    lum = rgb @ np.array([0.2126, 0.7152, 0.0722])
    lum = np.clip((lum - lum.mean()) / max(lum.std(), 1e-6) * 0.12 + 0.5, 0.0, 1.0)
    srgb = np.round(linear_para_srgb(lum) * 255.0).astype(np.uint8)
    destino = os.path.join(RAIZ, "data", "textures", "corrida", "penugem.png")
    Image.fromarray(np.stack([srgb] * 3, axis=-1), "RGB").save(destino, optimize=True)
    print(f"{'penugem':11s} -> {os.path.relpath(destino, RAIZ)}")


if __name__ == "__main__":
    main()
