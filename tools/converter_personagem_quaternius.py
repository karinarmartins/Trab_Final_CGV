"""
Gera data/models/personagem.skin: a personagem com esqueleto, pesos de
skinning, roupa e animações, para a animação esquelética do jogo (veja
src/esqueleto.cpp e src/shader_vertex.glsl).

Fontes (veja data/FONTES.txt):
  - corpo, olhos, sobrancelhas e cabelo: "Universal Base Characters"
    (Quaternius, CC0): Superhero_Female_FullBody.gltf e Hair_Long.gltf;
  - animações: "Universal Animation Library" (Quaternius, CC0), que usa o
    mesmo esqueleto (65 ossos, mesmos nomes);
  - vestido: exportado do CLO3D (olenash-3dartist, CGTrader);
  - sandálias de salto: "Babydoll Lingerie Shoes" (CGTrader, gratuito; só os sapatos).

Etapas:
  1. Esqueleto da personagem (pose de repouso "T") e malhas com pesos.
  2. Salto alto: o pé é girado na ponta (rotação extra fixa nos ossos
     foot/ball, que o jogo aplica por cima das animações) e o corpo todo
     sobe (altura_salto). O ângulo é escolhido para a altura do calcanhar
     coincidir com a palmilha da sandália.
  3. Vestido: o corpete é puxado em direção à pele e depois o tecido é
     afastado do corpo onde ficaria a menos de FOLGA_VESTIDO da pele (na
     normal do ponto mais próximo do corpo). Os dois deslocamentos são
     suavizados sobre o tecido, para não rasgar nem fazer dentes. Cada ponto
     copia os pesos do vértice do corpo mais próximo (a saia, abaixo do
     quadril, segue metade a bacia e metade as coxas, sem divisão no meio).
  4. Sandálias: escaladas, giradas na direção do pé e posicionadas sob ele
     na pose do salto, presas rigidamente ao osso do pé (calcanhar) ou dos
     dedos (frente).
  5. Animações escolhidas (CLIPS), amostradas a 30 quadros por segundo e
     "transferidas" para o esqueleto da personagem: em cada osso usamos a
     rotação da animação relativa à pose de repouso do esqueleto da
     animação, aplicada sobre a pose de repouso da personagem.

Formato do arquivo (little endian; matrizes em ordem de coluna, como o glm):
  "SKN1"
  int nJ; por osso: char nome[32]; int pai; float t[3]; float q[4] (x,y,z,w);
          float s[3]; float inversa_bind[16]; float q_extra[4]
  float altura_salto, assento_y, assento_z, velocidade_andar, costas
  int nM; por malha: char nome[32]; int material; int nV; int nI;
          nV * (pos[3], normal[3], uv[2], ossos[4], pesos[4]) floats; nI uint32
  int nC; por clip: char nome[32]; float duracao; int nQuadros;
          nQuadros * nJ * (t[3], q[4]) floats

Uso:
  python tools/converter_personagem_quaternius.py <pasta Universal Base Characters>
         <UAL1_Standard.glb> <UAL1_Standard_RM.glb> <vestido.obj> <dress_diffuse.png>
         <sapatos.obj> <T_Bodysuit_Shoes_bcolor.jpg>
(requer numpy, scipy e Pillow; com a variável de ambiente DEPURAR=<arquivo.npz>
 grava também as malhas intermediárias, para inspeção)
"""

import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image
from scipy.sparse import coo_matrix
from scipy.spatial import cKDTree

RAIZ     = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
MODELOS  = os.path.join(RAIZ, "data", "models")
TEXTURAS = os.path.join(RAIZ, "data", "textures")

# Materiais: mesmos valores do enum Material em include/cena.h
MAT_PELE, MAT_CABELO, MAT_OLHO, MAT_SAPATO, MAT_VESTIDO = 12, 21, 22, 23, 24

CLIPS = ["Idle_Loop", "Walk_Loop", "Sitting_Enter", "Sitting_Idle_Loop",
         "Sitting_Exit", "Interact", "Death01"]
QPS = 30.0  # quadros por segundo na amostragem das animações

# Vestido
FOLGA_VESTIDO = 0.012  # distância mínima entre o tecido e a pele
Y_QUADRIL     = 0.84   # abaixo disso a saia segue bacia + coxa

# Sandálias (medidas no arquivo original, em metros, no sistema dele)
SAPATO_CHAO            = -0.182  # ponta do salto
SAPATO_PALMILHA_TRAS   = -0.092  # palmilha sob o calcanhar
SAPATO_PALMILHA_FRENTE = -0.165  # palmilha sob os dedos


# ---------------------------------------------------------------------------
# Leitura de glTF / glb

_TIPOS = {5126: ("f", 4), 5125: ("I", 4), 5123: ("H", 2), 5121: ("B", 1)}
_COMP  = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
_NORM  = {5121: 255.0, 5123: 65535.0}


class Gltf:
    def __init__(self, caminho):
        if caminho.lower().endswith(".glb"):
            dados = open(caminho, "rb").read()
            n = struct.unpack_from("<I", dados, 12)[0]
            self.g = json.loads(dados[20:20 + n])
            m = struct.unpack_from("<I", dados, 20 + n)[0]
            self.bufs = [dados[28 + n:28 + n + m]]
        else:
            self.g = json.load(open(caminho, encoding="utf-8"))
            pasta = os.path.dirname(caminho)
            self.bufs = [open(os.path.join(pasta, b["uri"]), "rb").read() for b in self.g["buffers"]]

    def acessor(self, i):
        a = self.g["accessors"][i]
        bv = self.g["bufferViews"][a["bufferView"]]
        fmt, tam = _TIPOS[a["componentType"]]
        n = _COMP[a["type"]]
        ini = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        passo = bv.get("byteStride", tam * n)
        b = self.bufs[bv["buffer"]]
        d = np.array([struct.unpack_from("<" + fmt * n, b, ini + k * passo) for k in range(a["count"])], dtype=np.float64)
        if a.get("normalized") and a["componentType"] in _NORM:
            d /= _NORM[a["componentType"]]
        return d

    def malhas(self):
        out = {}
        for m in self.g["meshes"]:
            p = m["primitives"][0]
            at = p["attributes"]
            d = {"P": self.acessor(at["POSITION"]), "N": self.acessor(at["NORMAL"]),
                 "T": self.acessor(at["TEXCOORD_0"]),
                 "I": self.acessor(p["indices"]).astype(np.int64).ravel()}
            if "JOINTS_0" in at:
                d["J"] = self.acessor(at["JOINTS_0"]).astype(np.int64)
                d["W"] = self.acessor(at["WEIGHTS_0"])
            out[m["name"]] = d
        return out


# ---------------------------------------------------------------------------
# Quatérnios e matrizes

def q_mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return np.array([aw * bx + ax * bw + ay * bz - az * by,
                     aw * by - ax * bz + ay * bw + az * bx,
                     aw * bz + ax * by - ay * bx + az * bw,
                     aw * bw - ax * bx - ay * by - az * bz])


def q_inv(q):
    return np.array([-q[0], -q[1], -q[2], q[3]])


def q_eixo(eixo, ang):
    eixo = np.asarray(eixo, dtype=np.float64)
    eixo = eixo / np.linalg.norm(eixo)
    s = math.sin(ang / 2.0)
    return np.array([eixo[0] * s, eixo[1] * s, eixo[2] * s, math.cos(ang / 2.0)])


def q_mat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w),     2 * (x * z + y * w)],
                     [2 * (x * y + z * w),     1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w),     2 * (y * z + x * w),     1 - 2 * (x * x + y * y)]])


def trs(t, q, s):
    M = np.eye(4)
    M[:3, :3] = q_mat(q) * np.asarray(s)
    M[:3, 3] = t
    return M


def nlerp(a, b, f):
    if np.dot(a, b) < 0.0:
        b = -b
    q = a * (1.0 - f) + b * f
    return q / np.linalg.norm(q)


# ---------------------------------------------------------------------------
# Esqueleto

class Esqueleto:
    def __init__(self, gltf):
        g = gltf.g
        nos = g["nodes"]
        self.juntas = g["skins"][0]["joints"]
        self.nomes = [nos[j]["name"] for j in self.juntas]
        self.indice = {n: i for i, n in enumerate(self.nomes)}
        pai_no = {c: i for i, n in enumerate(nos) for c in n.get("children", [])}
        self.pai = [self.juntas.index(pai_no[j]) if j in pai_no and pai_no[j] in self.juntas else -1
                    for j in self.juntas]
        self.t = [np.array(nos[j].get("translation", [0.0, 0.0, 0.0])) for j in self.juntas]
        self.q = [np.array(nos[j].get("rotation", [0.0, 0.0, 0.0, 1.0])) for j in self.juntas]
        self.s = [np.array(nos[j].get("scale", [1.0, 1.0, 1.0])) for j in self.juntas]
        self.extra = [np.array([0.0, 0.0, 0.0, 1.0]) for _ in self.juntas]
        self.altura = 0.0  # altura do salto (translação extra do osso raiz)
        self.rest = self.globais(self.t, self.q, com_extra=False, com_altura=False)
        self.inv_bind = [np.linalg.inv(G) for G in self.rest]

    def globais(self, t, q, com_extra=True, com_altura=True):
        n = len(self.nomes)
        G = [None] * n

        def calc(i):
            if G[i] is None:
                qi = q_mul(q[i], self.extra[i]) if com_extra else q[i]
                L = trs(t[i], qi, self.s[i])
                if self.pai[i] >= 0:
                    G[i] = calc(self.pai[i]) @ L
                else:
                    T = np.eye(4)
                    if com_altura:
                        T[1, 3] = self.altura
                    G[i] = T @ L
            return G[i]

        for i in range(n):
            calc(i)
        return G

    def descendentes(self, i):
        lista = [i]
        for k, p in enumerate(self.pai):
            if p == i:
                lista += self.descendentes(k)
        return lista


def skin(P, N, J, W, G, inv_bind):
    """Linear blend skinning (o mesmo que o vertex shader faz)."""
    S = np.array([G[j] @ inv_bind[j] for j in range(len(G))])  # (nJ, 4, 4)
    M = np.einsum("vk,vkab->vab", W, S[J])                    # (nV, 4, 4)
    Ph = np.concatenate([P, np.ones((len(P), 1))], axis=1)
    P2 = np.einsum("vab,vb->va", M, Ph)[:, :3]
    N2 = np.einsum("vab,vb->va", M[:, :3, :3], N)
    N2 /= np.linalg.norm(N2, axis=1, keepdims=True) + 1e-12
    return P2, N2


def normalizar_pesos(J, W):
    W = W / np.maximum(W.sum(axis=1, keepdims=True), 1e-9)
    return J, W


# ---------------------------------------------------------------------------
# Animações

class Animacoes:
    def __init__(self, gltf):
        self.gltf = gltf
        g = gltf.g
        self.nos = g["nodes"]
        self.por_nome = {a["name"]: a for a in g["animations"]}
        self.rest_q = {n["name"]: np.array(n.get("rotation", [0.0, 0.0, 0.0, 1.0])) for n in self.nos}
        self.rest_t = {n["name"]: np.array(n.get("translation", [0.0, 0.0, 0.0])) for n in self.nos}

    def canais(self, nome):
        a = self.por_nome[nome]
        out = {}
        for ch in a["channels"]:
            s = a["samplers"][ch["sampler"]]
            no = self.nos[ch["target"]["node"]]["name"]
            out[(no, ch["target"]["path"])] = (self.gltf.acessor(s["input"]).ravel(),
                                               self.gltf.acessor(s["output"]))
        dur = max(v[0][-1] for v in out.values())
        return out, dur

    @staticmethod
    def amostrar(tempos, valores, t, rot):
        if t <= tempos[0]:
            return valores[0]
        if t >= tempos[-1]:
            return valores[-1]
        k = int(np.searchsorted(tempos, t)) - 1
        f = (t - tempos[k]) / (tempos[k + 1] - tempos[k])
        if rot:
            return nlerp(valores[k], valores[k + 1], f)
        return valores[k] * (1.0 - f) + valores[k + 1] * f


def transferir(anim, esq, nome_clip, escala_pelvis):
    """Quadros (lista de (t, q) por osso) do clip no esqueleto da personagem."""
    canais, dur = anim.canais(nome_clip)
    n = max(2, int(round(dur * QPS)) + 1)
    quadros = []
    for k in range(n):
        t = dur * k / (n - 1)
        ts, qs = [], []
        for i, nome in enumerate(esq.nomes):
            q = esq.q[i]
            tr = esq.t[i]
            if (nome, "rotation") in canais:
                qa = Animacoes.amostrar(*canais[(nome, "rotation")], t, True)
                # rotação relativa ao repouso da animação, sobre o repouso da personagem
                q = q_mul(esq.q[i], q_mul(q_inv(anim.rest_q[nome]), qa))
                q /= np.linalg.norm(q)
            if nome == "pelvis" and (nome, "translation") in canais:
                ta = Animacoes.amostrar(*canais[(nome, "translation")], t, False)
                tr = esq.t[i] + (ta - anim.rest_t[nome]) * escala_pelvis
            ts.append(tr)
            qs.append(q)
        quadros.append((ts, qs))
    return dur, quadros


def velocidade_andar(anim_rm, escala_pelvis):
    """Velocidade (m/s) do clip de andar, medida na versão com root motion."""
    canais, dur = anim_rm.canais("Walk_Loop")
    desloc = np.zeros(3)
    for nome in ("root", "pelvis"):
        if (nome, "translation") in canais:
            tempos, val = canais[(nome, "translation")]
            if nome == "root":
                # a translação da raiz já está no sistema do mundo (y para cima)
                desloc += val[-1] - val[0]
    horizontal = math.hypot(desloc[0], desloc[2]) * escala_pelvis
    return horizontal / dur


# ---------------------------------------------------------------------------
# Texturas

def textura_pele(origem, destino):
    """Batom vermelho pintado sobre os lábios da textura (mantém o sombreado)."""
    im = np.asarray(Image.open(origem).convert("RGB")).astype(np.float32) / 255.0
    x0, x1, y0, y1 = 290, 465, 490, 585  # caixa da boca (pixels de 2048x2048)
    reg = im[y0:y1, x0:x1]
    r, g, b = reg[..., 0], reg[..., 1], reg[..., 2]
    sat = (r - g) / np.maximum(r, 1e-3)
    mascara = np.clip((sat - 0.37) / 0.05, 0.0, 1.0)
    yy, xx = np.mgrid[0:y1 - y0, 0:x1 - x0]
    cx, cy = (x1 - x0) / 2.0, (y1 - y0) / 2.0
    d = ((xx - cx) / (0.5 * (x1 - x0))) ** 2 + ((yy - cy) / (0.5 * (y1 - y0))) ** 2
    mascara *= np.clip((0.85 - d) / 0.2, 0.0, 1.0)
    lum = (0.30 * r + 0.59 * g + 0.11 * b)[..., None]
    batom = np.array([0.78, 0.06, 0.12], dtype=np.float32) * (0.35 + 1.3 * lum)
    reg[:] = reg * (1.0 - mascara[..., None]) + np.clip(batom, 0.0, 1.0) * mascara[..., None]
    Image.fromarray((im * 255.0 + 0.5).astype(np.uint8)).save(destino, quality=92)


# ---------------------------------------------------------------------------
# OBJ (vestido e sapatos): expande os cantos v/vt/vn em vértices únicos

def ler_obj(caminho, escala):
    V, VT, VN, faces = [], [], [], []
    for l in open(caminho, encoding="utf-8", errors="replace"):
        if l.startswith("v "):
            V.append([float(c) * escala for c in l.split()[1:4]])
        elif l.startswith("vt "):
            VT.append([float(c) for c in l.split()[1:3]])
        elif l.startswith("vn "):
            VN.append([float(c) for c in l.split()[1:4]])
        elif l.startswith("f "):
            faces.append([tuple(int(i) - 1 for i in t.split("/")) for t in l.split()[1:]])
    mapa, P, N, T, I = {}, [], [], [], []
    for f in faces:
        idx = []
        for c in f:
            if c not in mapa:
                mapa[c] = len(P)
                P.append(V[c[0]])
                T.append(VT[c[1]])
                N.append(VN[c[2]])
            idx.append(mapa[c])
        for k in range(1, len(idx) - 1):
            I += [idx[0], idx[k], idx[k + 1]]
    return {"P": np.array(P), "N": np.array(N), "T": np.array(T), "I": np.array(I, dtype=np.int64)}


def vizinho_mais_proximo(A, B, bloco=1500):
    """Para cada ponto de A, o índice do ponto mais próximo em B."""
    out = np.empty(len(A), dtype=np.int64)
    for k in range(0, len(A), bloco):
        d = ((A[k:k + bloco, None, :] - B[None, :, :]) ** 2).sum(axis=2)
        out[k:k + bloco] = d.argmin(axis=1)
    return out


def pesos_combinados(listas, nJ):
    """listas: [(fator, J (n,4), W (n,4)), ...] -> 4 maiores pesos por vértice."""
    n = len(listas[0][1])
    total = np.zeros((n, nJ))
    linhas = np.repeat(np.arange(n)[:, None], 4, axis=1)
    for fator, J, W in listas:
        np.add.at(total, (linhas, J), W * fator[:, None])
    J = np.argsort(-total, axis=1)[:, :4]
    W = np.take_along_axis(total, J, axis=1)
    return normalizar_pesos(J, W)


# ---------------------------------------------------------------------------

DEP = {}


def main():
    if len(sys.argv) < 8:
        print(__doc__)
        sys.exit(1)
    pacote, glb, glb_rm, vestido_obj, vestido_tex, sapato_obj, sapato_tex = sys.argv[1:8]

    base = os.path.join(pacote, "Base Characters")
    gc = Gltf(os.path.join(base, "Godot - UE", "Superhero_Female_FullBody.gltf"))
    esq = Esqueleto(gc)
    nJ = len(esq.nomes)
    m = gc.malhas()
    corpo = m["Superhero_Female"]
    corpo["J"], corpo["W"] = normalizar_pesos(corpo["J"], corpo["W"])
    for nome in ("Eyebrows", "Eyes"):
        m[nome]["J"], m[nome]["W"] = normalizar_pesos(m[nome]["J"], m[nome]["W"])
    cabelo = list(Gltf(os.path.join(pacote, "Hairstyles", "Origin at 0", "glTF (Godot)", "Hair_Long.gltf")).malhas().values())[0]
    cabeca = esq.indice["Head"]
    cabelo["J"] = np.tile([cabeca, 0, 0, 0], (len(cabelo["P"]), 1))
    cabelo["W"] = np.tile([1.0, 0.0, 0.0, 0.0], (len(cabelo["P"]), 1))

    # Lado (+x / -x) dos ossos "_l" e "_r"
    lado_l = 1.0 if esq.rest[esq.indice["foot_l"]][0, 3] > 0 else -1.0
    lado_de = {"l": lado_l, "r": -lado_l}

    # ---- Sandálias: arquivo original (centímetros)
    sap = ler_obj(sapato_obj, 0.01)
    comprimento_sapato = (sap["P"][:, 2].max() - sap["P"][:, 2].min())

    # ---- 2. Salto: ângulo do pé e altura do corpo
    def posar_salto(ang):
        for s in ("l", "r"):
            for nome, sinal in (("foot_", 1.0), ("ball_", -1.0)):
                i = esq.indice[nome + s]
                # eixo lateral (x do mundo) no sistema local do osso
                R = esq.rest[i][:3, :3]
                eixo = np.linalg.inv(R) @ np.array([1.0, 0.0, 0.0])
                esq.extra[i] = q_eixo(eixo, sinal * ang)
        G = esq.globais(esq.t, esq.q, com_extra=True, com_altura=False)
        return G, skin(corpo["P"], corpo["N"], corpo["J"], corpo["W"], G, esq.inv_bind)[0]

    pes = {}
    for s in ("l", "r"):
        ossos = set(esq.descendentes(esq.indice["foot_" + s]))
        peso = np.array([sum(w for j, w in zip(J, W) if j in ossos) for J, W in zip(corpo["J"], corpo["W"])])
        pes[s] = peso > 0.5

    def medir(P, s):
        # calcanhar: os 3 cm de trás do pé; dedos: os 8 cm da frente
        F = P[pes[s]]
        tras = F[F[:, 2] < F[:, 2].min() + 0.03]
        frente = F[F[:, 2] > F[:, 2].max() - 0.08]
        return tras[:, 1].min(), frente[:, 1].min(), F

    def subida(P):
        c, d, _ = medir(P, "l")
        return c - d

    # Sinal da rotação que levanta o calcanhar
    sinal_ang = 1.0 if subida(posar_salto(0.3)[1]) > subida(posar_salto(0.0)[1]) else -1.0

    # Escala da sandália: comprimento do pé (reto, pose de repouso) sobre o
    # comprimento da palmilha (inclinada) da sandália, com 3% de folga
    F0 = corpo["P"][pes["l"]]
    comprimento_pe = F0[:, 2].max() - F0[:, 2].min()
    rampa = SAPATO_PALMILHA_TRAS - SAPATO_PALMILHA_FRENTE
    escala_sapato = comprimento_pe * 1.03 / math.hypot(comprimento_sapato, rampa)

    def erro(ang):
        _, P = posar_salto(sinal_ang * ang)
        return subida(P) - rampa * escala_sapato, escala_sapato

    a0, a1 = 0.0, 1.2
    for _ in range(30):  # bisseção
        meio = 0.5 * (a0 + a1)
        if erro(meio)[0] < 0.0:
            a0 = meio
        else:
            a1 = meio
    angulo = sinal_ang * 0.5 * (a0 + a1)
    _, P_salto = posar_salto(angulo)
    dedos_y = min(medir(P_salto, "l")[1], medir(P_salto, "r")[1])
    palmilha_frente = (SAPATO_PALMILHA_FRENTE - SAPATO_CHAO) * escala_sapato
    esq.altura = palmilha_frente + 0.004 - dedos_y
    print("Salto: pé girado %.1f graus, corpo sobe %.3f m, sandália escalada %.2fx"
          % (math.degrees(angulo), esq.altura, escala_sapato))

    # ---- 4. Sandálias: posiciona cada pé e prende aos ossos
    G_salto = esq.globais(esq.t, esq.q, com_extra=True, com_altura=True)
    P_salto = P_salto + np.array([0.0, esq.altura, 0.0])
    partes = []
    for s in ("l", "r"):
        lado = lado_de[s]
        escolha = sap["P"][:, 0] * lado > 0
        idx_v = np.where(escolha)[0]
        novo = -np.ones(len(sap["P"]), dtype=np.int64)
        novo[idx_v] = np.arange(len(idx_v))
        tri = sap["I"].reshape(-1, 3)
        tri = tri[escolha[tri].all(axis=1)]
        P = sap["P"][idx_v].copy()
        F = P_salto[pes[s]]
        # escala em volta do ponto de apoio; chão do sapato em y = 0
        cx = 0.5 * (P[:, 0].min() + P[:, 0].max())
        P = (P - np.array([cx, SAPATO_CHAO, P[:, 2].min()])) * escala_sapato
        # gira a sandália em torno do eixo vertical para seguir a direção
        # do pé (o pé do modelo aponta um pouco para dentro; a sandália,
        # para fora) e centraliza o calcanhar dela sob o calcanhar do pé
        def eixo(Q):
            tras = Q[Q[:, 2] < Q[:, 2].min() + 0.03].mean(axis=0)
            frente = Q[Q[:, 2] > Q[:, 2].max() - 0.03].mean(axis=0)
            return tras, math.atan2(frente[0] - tras[0], frente[2] - tras[2])
        calc_pe, dir_pe = eixo(F)
        _, dir_sap = eixo(P)
        th = dir_pe - dir_sap
        Ry = np.array([[math.cos(th), 0.0, math.sin(th)], [0.0, 1.0, 0.0], [-math.sin(th), 0.0, math.cos(th)]])
        P = P @ Ry.T
        Nn = sap["N"][idx_v] @ Ry.T
        calc_sap, _ = eixo(P)
        P += np.array([calc_pe[0] - calc_sap[0], 0.0, F[:, 2].min() - 0.006 - P[:, 2].min()])
        DEP["sap_" + s] = P.copy(); DEP["pe_" + s] = F.copy(); DEP["sapI_" + s] = novo[tri]
        # preso ao pé (atrás da articulação dos dedos) ou aos dedos
        dedos, pe = esq.indice["ball_" + s], esq.indice["foot_" + s]
        osso = np.where(P[:, 2] > G_salto[dedos][2, 3], dedos, pe)
        # pose do salto -> pose de repouso (bind) de cada osso
        Ph = np.concatenate([P, np.ones((len(P), 1))], axis=1)
        Pb, Nb = np.empty_like(P), np.empty_like(Nn)
        for j in (pe, dedos):
            M = esq.rest[j] @ np.linalg.inv(G_salto[j])
            k = osso == j
            Pb[k] = (Ph[k] @ M.T)[:, :3]
            Nb[k] = Nn[k] @ M[:3, :3].T
        J = np.zeros((len(P), 4), dtype=np.int64)
        J[:, 0] = osso
        W = np.zeros((len(P), 4))
        W[:, 0] = 1.0
        partes.append({"P": Pb, "N": Nb, "T": sap["T"][idx_v], "I": novo[tri].ravel(), "J": J, "W": W})
    sapato = {k: np.concatenate([partes[0][k], partes[1][k]]) for k in ("P", "N", "T", "J", "W")}
    sapato["I"] = np.concatenate([partes[0]["I"], partes[1]["I"] + len(partes[0]["P"])])

    # ---- 3. Vestido
    ves = ler_obj(vestido_obj, 0.001)
    bracos = set(esq.descendentes(esq.indice["upperarm_l"]) + esq.descendentes(esq.indice["upperarm_r"]))
    peso_braco = np.array([sum(w for j, w in zip(J, W) if j in bracos) for J, W in zip(corpo["J"], corpo["W"])])
    sel = (peso_braco < 0.3) & (corpo["P"][:, 1] > 0.4)
    tronco, tronco_N = corpo["P"][sel], corpo["N"][sel]
    arvore_tronco = cKDTree(tronco)
    P = ves["P"]
    DEP["ves_P0"] = P.copy()

    def falta(P):
        """Quanto cada ponto do tecido está dentro da pele (ou mais perto que
        a folga), medido na normal do ponto mais próximo do corpo, e a direção."""
        dist, k = arvore_tronco.query(P)
        n = tronco_N[k]
        fora = ((P - tronco[k]) * n).sum(axis=1)
        # a saia (abaixo do quadril) fica um pouco mais solta, porque as
        # coxas se movem por baixo dela ao andar e sentar
        folga = FOLGA_VESTIDO + 0.008 * np.clip((Y_QUADRIL + 0.04 - P[:, 1]) / 0.04, 0.0, 1.0)
        d = np.where(dist < 0.08, np.maximum(folga - fora, 0.0), 0.0)
        return d, n

    # O afastamento é suavizado sobre o tecido (vizinhos num raio de 5 cm,
    # peso gaussiano): pontos próximos andam juntos, sem rasgos nem dentes
    pares = cKDTree(P).sparse_distance_matrix(cKDTree(P), 0.05, output_type="coo_matrix")
    w = np.exp(-pares.data ** 2 / (2 * 0.018 ** 2))
    Wm = coo_matrix((w, (pares.row, pares.col)), shape=(len(P), len(P))).tocsr()
    soma_w = 1.0 + np.asarray(Wm.sum(axis=1)).ravel()
    # O corpete (acima da cintura) foi modelado para outro corpo e fica
    # solto, mostrando o forro: puxamos o tecido em direção à pele
    dist, perto = arvore_tronco.query(P)
    corpete = np.clip((P[:, 1] - 1.0) / 0.08, 0.0, 1.0)
    puxa = np.clip(dist - FOLGA_VESTIDO, 0.0, 0.04) * corpete
    D = puxa[:, None] * (tronco[perto] - P) / np.maximum(dist, 1e-6)[:, None]
    P += (D + Wm @ D) / soma_w[:, None]
    afastados = np.zeros(len(P), dtype=bool)
    for _ in range(8):
        d, n = falta(P)
        afastados |= d > 0.0
        # dilatação suave (cada ponto puxa os vizinhos) seguida de média;
        # direção: média das normais dos pontos que precisam sair
        mag = d.copy()
        np.maximum.at(mag, pares.row, w * d[pares.col])
        mag = (mag + Wm @ mag) / soma_w
        V = d[:, None] * n
        V = V + Wm @ V
        tam = np.linalg.norm(V, axis=1, keepdims=True)
        V = np.where(tam > 1e-9, V / np.maximum(tam, 1e-9), 0.0)
        P += mag[:, None] * V
    print("Vestido: %d de %d pontos afastados do corpo (sobra %.1f mm)"
          % (afastados.sum(), len(P), 1000 * falta(P)[0].max()))
    # pesos: vértice do corpo mais próximo; a saia mistura bacia e coxa
    viz = vizinho_mais_proximo(P, corpo["P"])
    Jv, Wv = corpo["J"][viz], corpo["W"][viz]
    pelvis = esq.indice["pelvis"]
    coxa_pos = esq.indice["thigh_l" if lado_l > 0 else "thigh_r"]
    coxa_neg = esq.indice["thigh_r" if lado_l > 0 else "thigh_l"]
    zeros = np.zeros(len(P), dtype=np.int64)
    # a saia segue cada vez mais as coxas para baixo (metade no quadril,
    # 90% na barra), senão as pernas a atravessam ao andar e sentar; a parte
    # das coxas passa aos poucos de uma para a outra (sem divisão brusca no
    # meio, que rasgava a saia quando as pernas abrem)
    coxas = np.clip(0.8 + 0.2 * (Y_QUADRIL - P[:, 1]) / 0.08, 0.8, 1.0)
    lado = np.clip(P[:, 0] / 0.08, -1.0, 1.0)
    Js = np.stack([np.full(len(P), pelvis), np.full(len(P), coxa_pos), np.full(len(P), coxa_neg), zeros], axis=1)
    Ws = np.stack([1.0 - coxas, 0.5 * coxas * (1.0 + lado), 0.5 * coxas * (1.0 - lado), np.zeros(len(P))], axis=1)
    saia = np.clip((Y_QUADRIL + 0.06 - P[:, 1]) / 0.06, 0.0, 1.0)  # 0 acima, 1 abaixo do quadril
    ves["J"], ves["W"] = pesos_combinados([(1.0 - saia, Jv, Wv), (saia, Js, Ws)], nJ)

    # ---- 5. Animações
    anim = Animacoes(Gltf(glb))
    escala_pelvis = esq.t[pelvis][2] / anim.rest_t["pelvis"][2]
    clips = [(nome,) + transferir(anim, esq, nome, escala_pelvis) for nome in CLIPS]
    vel = velocidade_andar(Animacoes(Gltf(glb_rm)), escala_pelvis)
    if os.environ.get("DEPURAR"):  # poses de teste: andando e sentada
        for nome_clip, frac in (("Walk_Loop", 0.0), ("Walk_Loop", 0.25), ("Walk_Loop", 0.5), ("Sitting_Idle_Loop", 0.0)):
            quadros = next(c for c in clips if c[0] == nome_clip)[2]
            ts, qs = quadros[int(frac * (len(quadros) - 1))]
            G = esq.globais(ts, qs)
            chave = "%s_%d" % (nome_clip, int(frac * 100))
            for nome_m, d in (("corpo", corpo), ("ves", ves), ("sap", sapato)):
                DEP[chave + "_" + nome_m] = skin(d["P"], d["N"], d["J"], d["W"], G, esq.inv_bind)[0]
        DEP["sap_I"] = sapato["I"]

    # Medidas para sentar: altura da parte de baixo do quadril e posição da
    # bacia no clip "sentada" (o jogo coloca esse ponto sobre o assento)
    ts, qs = next(c for c in clips if c[0] == "Sitting_Idle_Loop")[2][0]
    G = esq.globais(ts, qs)
    P, _ = skin(corpo["P"], corpo["N"], corpo["J"], corpo["W"], G, esq.inv_bind)
    pv = G[pelvis][:3, 3]
    perto = P[(np.abs(P[:, 0]) < 0.15) & (np.abs(P[:, 2] - pv[2]) < 0.12) & (P[:, 1] < pv[1])]
    assento_y, assento_z = perto[:, 1].min(), pv[2]
    costas = -corpo["P"][:, 2].min()
    print("Andar: %.2f m/s; sentada: quadril apoia em y = %.3f, bacia em z = %.3f" % (vel, assento_y, assento_z))

    # ---- Saída
    malhas = [
        ("corpo", MAT_PELE, corpo),
        ("sobrancelhas", MAT_CABELO, m["Eyebrows"]),
        ("cabelo", MAT_CABELO, cabelo),
        ("olhos", MAT_OLHO, m["Eyes"]),
        ("vestido", MAT_VESTIDO, ves),
        ("sapatos", MAT_SAPATO, sapato),
    ]
    with open(os.path.join(MODELOS, "personagem.skin"), "wb") as out:
        nome32 = lambda s: s.encode("ascii")[:31].ljust(32, b"\0")
        out.write(b"SKN1")
        out.write(struct.pack("<i", nJ))
        for i, nome in enumerate(esq.nomes):
            out.write(nome32(nome))
            out.write(struct.pack("<i", esq.pai[i]))
            out.write(struct.pack("<3f", *esq.t[i]))
            out.write(struct.pack("<4f", *esq.q[i]))
            out.write(struct.pack("<3f", *esq.s[i]))
            out.write(struct.pack("<16f", *esq.inv_bind[i].T.ravel()))  # ordem de coluna
            out.write(struct.pack("<4f", *esq.extra[i]))
        out.write(struct.pack("<5f", esq.altura, assento_y, assento_z, vel, costas))
        out.write(struct.pack("<i", len(malhas)))
        for nome, mat, d in malhas:
            uv = d["T"].copy()
            if nome in ("corpo", "sobrancelhas", "cabelo", "olhos"):
                uv[:, 1] = 1.0 - uv[:, 1]  # glTF: v para baixo
            V = np.concatenate([d["P"], d["N"], uv, d["J"].astype(np.float64), d["W"]], axis=1).astype("<f4")
            out.write(nome32(nome))
            out.write(struct.pack("<iii", mat, len(V), len(d["I"])))
            out.write(V.tobytes())
            out.write(d["I"].astype("<u4").tobytes())
        out.write(struct.pack("<i", len(clips)))
        for nome, dur, quadros in clips:
            out.write(nome32(nome))
            out.write(struct.pack("<fi", dur, len(quadros)))
            dados = np.array([[list(t) + list(q) for t, q in zip(ts, qs)] for ts, qs in quadros], dtype="<f4")
            out.write(dados.tobytes())
    print("Escrito: data/models/personagem.skin")
    if os.environ.get("DEPURAR"):
        DEP["ves_P"] = ves["P"]; DEP["ves_I"] = ves["I"]; DEP["corpo_P"] = corpo["P"]; DEP["corpo_I"] = corpo["I"]; DEP["corpo_salto"] = P_salto
        np.savez(os.environ["DEPURAR"], **DEP)

    # ---- Texturas
    tex = os.path.join(base, "Textures")
    textura_pele(os.path.join(tex, "T_Superhero_Female_Light_BaseColor.png"),
                 os.path.join(TEXTURAS, "personagem_pele.jpg"))
    Image.open(os.path.join(pacote, "Hairstyles", "Textures", "T_Hair_2_BaseColor.png")).convert("RGB") \
         .resize((1024, 1024), Image.LANCZOS).save(os.path.join(TEXTURAS, "personagem_cabelo.jpg"), quality=90)
    Image.open(os.path.join(tex, "T_Eye_Brown.png")).convert("RGB").save(os.path.join(TEXTURAS, "personagem_olho.png"))
    Image.open(vestido_tex).convert("RGB").save(os.path.join(TEXTURAS, "vestido.jpg"), quality=90)
    Image.open(sapato_tex).convert("RGB").resize((1024, 1024), Image.LANCZOS) \
         .save(os.path.join(TEXTURAS, "sapatos.jpg"), quality=90)
    print("Texturas escritas em data/textures/")


if __name__ == "__main__":
    main()
