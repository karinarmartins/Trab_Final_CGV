"""
Encaixa o calcanhar da personagem na sandália, editando data/models/personagem.skin.

Na pose de salto alto calculada por converter_personagem_quaternius.py o
calcanhar do pé fica até ~3 cm abaixo da palmilha da sandália e aparece
por trás dela. Este script sobe os vértices de baixo do calcanhar até a
palmilha (+3 mm) e espalha o ajuste pelos vizinhos (raio de 7 cm), para o
calcanhar subir sem formar degrau. O deslocamento é medido na pose
"Idle_Loop" e levado para a pose de repouso (bind) pela matriz de skinning
de cada vértice, então vale em todas as animações.

Rode UMA única vez, logo depois de gerar o .skin com o conversor (rodar de
novo sobe o calcanhar outra vez):

    python tools/ajustar_calcanhar.py data/models/personagem.skin
"""
import struct
import sys

import numpy as np

RAIO = 0.07     # alcance do ajuste em volta dos vértices que tocam a palmilha
FOLGA = 0.003   # distância entre a sola do pé e a palmilha
ZONA = 0.08     # só a parte de trás do pé (calcanhar), em metros


def ler(arquivo):
    d = open(arquivo, "rb").read()
    assert d[:4] == b"SKN1"
    pos = [4]

    def rd(fmt):
        v = struct.unpack_from(fmt, d, pos[0])
        pos[0] += struct.calcsize(fmt)
        return v

    def nome():
        s = d[pos[0]:pos[0] + 32].split(b"\0")[0].decode()
        pos[0] += 32
        return s

    n = rd("<i")[0]
    ossos = []
    for _ in range(n):
        nm = nome()
        pai = rd("<i")[0]
        t = rd("<3f"); q = rd("<4f"); s = rd("<3f"); m = rd("<16f"); e = rd("<4f")
        ossos.append(dict(nome=nm, pai=pai, s=np.array(s), ib=np.array(m).reshape(4, 4).T, e=np.array(e)))
    medidas = rd("<5f")
    malhas = {}
    for _ in range(rd("<i")[0]):
        nm = nome()
        rd("<i")
        nv, ni = rd("<2i")
        malhas[nm] = (pos[0], np.frombuffer(d, "<f4", nv * 16, pos[0]).reshape(nv, 16).copy())
        pos[0] += nv * 64 + ni * 4
    clips = {}
    for _ in range(rd("<i")[0]):
        nm = nome()
        _, nq = rd("<fi")
        clips[nm] = np.frombuffer(d, "<f4", nq * n * 7, pos[0]).reshape(nq, n, 7)
        pos[0] += nq * n * 7 * 4
    return bytearray(d), ossos, medidas, malhas, clips


def qmul(a, b):
    return np.array([a[3]*b[0] + a[0]*b[3] + a[1]*b[2] - a[2]*b[1],
                     a[3]*b[1] - a[0]*b[2] + a[1]*b[3] + a[2]*b[0],
                     a[3]*b[2] + a[0]*b[1] - a[1]*b[0] + a[2]*b[3],
                     a[3]*b[3] - a[0]*b[0] - a[1]*b[1] - a[2]*b[2]])


def qmat(q):
    x, y, z, w = q
    return np.array([[1 - 2*(y*y + z*z), 2*(x*y - z*w), 2*(x*z + y*w), 0],
                     [2*(x*y + z*w), 1 - 2*(x*x + z*z), 2*(y*z - x*w), 0],
                     [2*(x*z - y*w), 2*(y*z + x*w), 1 - 2*(x*x + y*y), 0],
                     [0, 0, 0, 1]])


def transl(v):
    m = np.eye(4)
    m[:3, 3] = v
    return m


def matrizes_skin(ossos, medidas, quadro):
    """Matriz de cada osso (repouso -> pose), como em esqueleto.cpp."""
    n = len(ossos)
    G = [None] * n
    feito = [False] * n
    while not all(feito):
        for i, o in enumerate(ossos):
            if feito[i] or (o["pai"] >= 0 and not feito[o["pai"]]):
                continue
            L = transl(quadro[i, :3]) @ qmat(qmul(quadro[i, 3:], o["e"])) @ np.diag([*o["s"], 1.0])
            G[i] = G[o["pai"]] @ L if o["pai"] >= 0 else transl([0.0, medidas[0], 0.0]) @ L
            feito[i] = True
    return np.array([G[i] @ ossos[i]["ib"] for i in range(n)])


def posar(V, Ms):
    J = V[:, 8:12].astype(int)
    W = V[:, 12:16]
    Mv = np.einsum("nk,nkij->nij", W, Ms[J])
    P = np.einsum("nij,nj->ni", Mv, np.c_[V[:, :3], np.ones(len(V))])[:, :3]
    N = np.einsum("nij,nj->ni", Mv[:, :3, :3], V[:, 3:6])
    return P, N / np.linalg.norm(N, axis=1)[:, None], Mv


def main(arquivo):
    d, ossos, medidas, malhas, clips = ler(arquivo)
    idx = {o["nome"]: i for i, o in enumerate(ossos)}
    Ms = matrizes_skin(ossos, medidas, clips["Idle_Loop"][0])
    inicio, V = malhas["corpo"]
    P, N, Mv = posar(V, Ms)
    S, _, _ = posar(malhas["sapatos"][1], Ms)
    J = V[:, 8:12].astype(int)
    W = V[:, 12:16]

    total = 0
    for lado in ("l", "r"):
        pe = {idx["foot_" + lado], idx["ball_" + lado], idx.get("ball_leaf_" + lado, -1)}
        peso_pe = np.array([sum(w for j, w in zip(jj, ww) if j in pe) for jj, ww in zip(J, W)])
        x_pe = P[peso_pe > 0.5, 0].mean()
        sel = np.where((peso_pe > 0.05) & (np.sign(P[:, 0]) == np.sign(x_pe)))[0]
        sap = S[np.sign(S[:, 0]) == np.sign(x_pe)]
        z_tras = P[sel, 2].min()

        # Vértices de baixo do calcanhar que estão abaixo da palmilha
        sobe = np.zeros(len(P))
        for i in sel:
            x, y, z = P[i]
            if z > z_tras + ZONA or N[i, 1] > -0.2:
                continue
            perto = sap[(abs(sap[:, 0] - x) < 0.012) & (abs(sap[:, 2] - z) < 0.012)
                        & (sap[:, 1] < y + 0.03) & (sap[:, 1] > y - 0.06)]
            if len(perto):
                sobe[i] = max(0.0, perto[:, 1].max() + FOLGA - y)

        # Espalha pelos vizinhos, diminuindo com a distância
        for i in sel:
            dist = np.linalg.norm(P[sel] - P[i], axis=1)
            m = dist < RAIO
            dy = np.max(sobe[sel][m] * (1.0 - dist[m] / RAIO))
            if dy > 0.0:
                V[i, :3] += np.linalg.solve(Mv[i, :3, :3], [0.0, dy, 0.0])
                total += 1
        print("pé %s: calcanhar sobe até %.1f cm" % (lado, 100 * sobe.max()))

    d[inicio:inicio + V.nbytes] = V.astype("<f4").tobytes()
    open(arquivo, "wb").write(d)
    print("%d vértices ajustados em %s" % (total, arquivo))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "data/models/personagem.skin")
