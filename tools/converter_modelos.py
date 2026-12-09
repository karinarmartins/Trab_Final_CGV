"""
Converte os modelos do "Furniture Kit" da Kenney (CC0, https://kenney.nl/assets/furniture-kit,
também em https://opengameart.org/content/furniture-kit) para o formato usado no jogo.

O que o script faz com cada modelo:
  - escala de 0.2 (1 unidade da Kenney = 20 cm), para o modelo ficar em metros;
  - centraliza em x e z e apoia no chão (menor y = 0);
  - gira 180 graus em torno de Y quando necessário, para a FRENTE do móvel
    ficar virada para +z (convenção do jogo);
  - separa as faces por material: cada material vira um objeto nomeado
    "<nome>_<material>" (ex: "sofa_carpet"). Assim o jogo aplica uma
    textura diferente em cada parte, e o carregador tinyobjloader do código
    base encontra um nome em cada objeto.

Uso:  python tools/converter_modelos.py <pasta Models da Kenney> data/models
"""

import os
import sys

ESCALA = 0.2

# nome no jogo -> (arquivo da Kenney, girar 180 graus?)
MODELOS = {
    "mesa":          ("table",             False),
    "cadeira":       ("chair",             True),
    "sofa":          ("loungeSofa",        True),
    "cama":          ("bedDouble",         True),
    "geladeira":     ("kitchenFridge",     False),
    "armario":       ("kitchenCabinet",    True),
    "cozinha_pia":   ("kitchenSink",       True),
    "vaso":          ("toilet",            True),
    "pia":           ("bathroomSink",      True),
    "luminaria":     ("lampRoundFloor",    False),
    "rack_tv":       ("cabinetTelevision", False),
    "televisao":     ("televisionModern",  False),
    "planta":        ("plantSmall1",       False),
}


def converter(origem, destino, nome, arquivo, girar):
    v, vt, vn = [], [], []
    faces = {}  # material -> lista de faces (texto já com índices)
    ordem = []
    material = "padrao"
    with open(os.path.join(origem, arquivo + ".obj")) as f:
        for linha in f:
            p = linha.split()
            if not p:
                continue
            if p[0] == "v":
                v.append([float(x) for x in p[1:4]])
            elif p[0] == "vt":
                vt.append(p[1:3])
            elif p[0] == "vn":
                vn.append([float(x) for x in p[1:4]])
            elif p[0] == "usemtl":
                material = p[1]
            elif p[0] == "f":
                if material not in faces:
                    faces[material] = []
                    ordem.append(material)
                faces[material].append(" ".join(p[1:]))

    xs = [q[0] for q in v]; ys = [q[1] for q in v]; zs = [q[2] for q in v]
    cx = (min(xs) + max(xs)) / 2
    cz = (min(zs) + max(zs)) / 2
    y0 = min(ys)
    s = -1.0 if girar else 1.0  # giro de 180 graus: (x, z) -> (-x, -z)

    os.makedirs(destino, exist_ok=True)
    with open(os.path.join(destino, nome + ".obj"), "w") as out:
        out.write("# Convertido de '%s.obj' (Kenney Furniture Kit, CC0) por tools/converter_modelos.py\n" % arquivo)
        for x, y, z in v:
            out.write("v %.5f %.5f %.5f\n" % (s * (x - cx) * ESCALA, (y - y0) * ESCALA, s * (z - cz) * ESCALA))
        for t in vt:
            out.write("vt %s %s\n" % (t[0], t[1]))
        for x, y, z in vn:
            out.write("vn %.5f %.5f %.5f\n" % (s * x, y, s * z))
        for m in ordem:
            out.write("o %s_%s\n" % (nome, m))
            for face in faces[m]:
                out.write("f %s\n" % face)

    print("%-12s <- %-18s materiais: %s" % (nome, arquivo, ", ".join(ordem)))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(1)
    for nome, (arquivo, girar) in MODELOS.items():
        converter(sys.argv[1], sys.argv[2], nome, arquivo, girar)
