"""
Converte o personagem "Character for game low poly" (CC0, OpenGameArt:
https://opengameart.org/content/character-for-game-low-poly-3d-fbx-obj-no-copyright)
para o formato do jogo.

O arquivo original é uma peça só, em pose "T" (braços abertos). Para animar o
personagem com um modelo hierárquico (andar, sentar, deitar, comer), o
script separa as faces em partes, pela posição de cada face:
  - pernas: abaixo da virilha, divididas pelo lado (x < 0 / x > 0);
  - braços: na altura dos ombros e mais para fora que o tronco;
  - tronco: o resto (inclui a cabeça).
Cada parte ainda é separada por material ("pele", "calca", "camisa",
"sapato"), e cada objeto de saída se chama "personagem_<parte>_<material>".
O material original "SAPATO" cobre a camiseta e os tênis; separamos os dois
pela altura, para terem cores diferentes no jogo.

O modelo não tem coordenadas de textura: no jogo as texturas são aplicadas
por projeção planar (veja ProjecaoPlanar em shader_fragment.glsl).

Uso:  python tools/converter_personagem.py <PERSONAGEM.obj> data/models
"""

import os
import sys

ALTURA_FINAL = 1.80  # metros
Y_VIRILHA    = 0.80  # (unidades originais = metros) abaixo disso é perna
Y_OMBRO      = 1.30  # acima disso e com |x| > X_OMBRO é braço
X_OMBRO      = 0.21
Y_TENIS      = 0.30  # material "SAPATO" abaixo disso é tênis; acima, camiseta

MATERIAIS = {"PELE.001": "pele", "CALCA.001": "calca", "SAPATO.001": "roupa"}


def main(arquivo, destino):
    v, vn = [], []
    faces = []  # (material, lista de "v//vn")
    material = None
    with open(arquivo) as f:
        for linha in f:
            p = linha.split()
            if not p:
                continue
            if p[0] == "v":
                v.append([float(c) for c in p[1:4]])
            elif p[0] == "vn":
                vn.append(p[1:4])
            elif p[0] == "usemtl":
                material = MATERIAIS.get(p[1], "roupa")
            elif p[0] == "f":
                faces.append((material, p[1:]))

    y0 = min(q[1] for q in v)
    y1 = max(q[1] for q in v)
    escala = ALTURA_FINAL / (y1 - y0)

    partes = {}
    for material, idx in faces:
        pts = [v[int(t.split("/")[0]) - 1] for t in idx]
        cx = sum(q[0] for q in pts) / len(pts)
        cy = sum(q[1] for q in pts) / len(pts) - y0

        if cy < Y_VIRILHA:
            parte = "perna_pos" if cx > 0 else "perna_neg"
        elif cy > Y_OMBRO and abs(cx) > X_OMBRO:
            parte = "braco_pos" if cx > 0 else "braco_neg"
        else:
            parte = "tronco"

        if material == "roupa":
            material = "sapato" if cy < Y_TENIS else "camisa"

        partes.setdefault("%s_%s" % (parte, material), []).append(idx)

    os.makedirs(destino, exist_ok=True)
    with open(os.path.join(destino, "personagem.obj"), "w") as out:
        out.write("# Convertido de '%s' (CC0) por tools/converter_personagem.py\n" % os.path.basename(arquivo))
        for x, y, z in v:
            out.write("v %.5f %.5f %.5f\n" % (x * escala, (y - y0) * escala, z * escala))
        for n in vn:
            out.write("vn %s %s %s\n" % (n[0], n[1], n[2]))
        for nome in sorted(partes):
            out.write("o personagem_%s\n" % nome)
            for idx in partes[nome]:
                out.write("f %s\n" % " ".join(idx))

    for nome in sorted(partes):
        print("%-18s %4d faces" % (nome, len(partes[nome])))
    print("escala %.3f" % escala)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(1)
    main(sys.argv[1], sys.argv[2])
