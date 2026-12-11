#version 330 core

// Atributos interpolados pelo rasterizador (veja shader_vertex.glsl)
in vec4 position_world;
in vec4 position_model;
in vec4 normal;
in vec4 normal_model;
in vec2 texcoords;
in vec3 gouraud_diffuse;
in vec3 gouraud_specular;

// Matrizes computadas no código C++ e enviadas para a GPU
uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

// Materiais. DEVEM ter os mesmos valores do enum Material em cena.h.
#define MAT_PISO_MADEIRA   0
#define MAT_PISO_AZULEJO   1
#define MAT_PAREDE_INTERNA 2
#define MAT_PAREDE_TIJOLO  3
#define MAT_MADEIRA        4
#define MAT_TECIDO         5
#define MAT_TECIDO_CLARO   6
#define MAT_CERAMICA       7
#define MAT_METAL          8
#define MAT_GRAMA          9
#define MAT_ESTATUA        10
#define MAT_LAMPADA        11
#define MAT_PELE           12
#define MAT_CAMISA         13
#define MAT_CALCA          14
#define MAT_UI             15
#define MAT_PEDRA          16
#define MAT_FOLHAGEM       17
#define MAT_TELA           18
#define MAT_SOMBRA         19
#define MAT_PLANTA         20
#define MAT_CABELO         21
#define MAT_OLHO           22
#define MAT_SAPATO         23
#define MAT_VESTIDO        24
#define MAT_ASFALTO        25
#define MAT_FAIXA          26
#define MAT_LATARIA        27
#define MAT_MOEDA          28
#define MAT_PINTURA        29
#define MAT_PISTA          30
#define MAT_PNEU           31
#define MAT_PLASTICO       32
#define MAT_MADEIRA_PINTADA 33
#define MAT_TELHA          34
#define MAT_CONCRETO       35
#define MAT_ACO            36
#define MAT_VIDRO          37
#define MAT_PENUGEM        38
#define MAT_REBOCO         39
#define MAT_TABUAS         40
#define MAT_CASCA          41
#define MAT_FOLHAS         42
#define MAT_ROCHA          43
#define MAT_PAPELAO        44
#define MAT_PIZZA          45
#define MAT_PARTICULA      46
uniform int object_id;

// Partículas (veja particulas.h): x = opacidade, y = 1 se escurece com a
// luz da cena, z = onde começa a borda suave (0 a 1)
uniform vec4 particula;

// Cor base de MAT_LATARIA e MAT_PINTURA (carros, cones, placas...), em
// espaço linear
uniform vec3 base_color;

// Neblina da corrida (evento bônus): rgb = cor (espaço linear), a =
// densidade. a = 0 = cena da casa, que usa a névoa de "fog_color".
uniform vec4 fog;

// Tamanho real (em metros) da peça sendo desenhada. Usado para repetir a
// textura conforme o tamanho, em vez de esticar a imagem.
uniform vec3 object_scale;

// Destaque (modo decoração / interface): rgb = cor, a = intensidade
uniform vec4 highlight;
uniform float emissao_hdr; // multiplica a cor das luzes (MAT_UI): > 1 na cena, 1 na interface

// Parâmetros da axis-aligned bounding box (AABB) do modelo
uniform vec4 bbox_min;
uniform vec4 bbox_max;

// Fontes de luz. Sol e ambiente mudam com a hora do dia (veja cena.cpp).
uniform vec4 sun_direction; // sentido do ponto para o sol (luz direcional)
uniform vec3 sun_color;
uniform vec3 ambient_color;
#define MAX_LAMPADAS 16      // mesmo valor de cena.h
uniform vec4 lamp_position[MAX_LAMPADAS]; // xyz = posição de cada lâmpada acesa (luz pontual), w = intensidade
uniform int  lamp_count;                  // quantas posições acima são válidas
uniform vec3 lamp_color;

// Faróis do carro na corrida: holofotes (spotlights). Só iluminam dentro de
// um cone em volta de "farol_dir", e a luz cai devagar com a distância (o
// facho vai longe).
#define MAX_FAROIS 2
uniform int  farol_count;
uniform vec4 farol_pos[MAX_FAROIS]; // xyz = posição, w = intensidade
uniform vec4 farol_dir;             // para onde o carro aponta (normalizado, um pouco para baixo)
uniform vec3 farol_color;

// Cômodo de um ponto (mesma função Cena_Comodo de cena.cpp): 0 = fora da
// casa, 1 = sala/cozinha, 2 = quarto, 3 = banheiro. As paredes bloqueiam a
// luz das lâmpadas: cada lâmpada só ilumina os pontos do cômodo dela. As
// faces das paredes ficam do lado certo (ex: a face x = 0.94 da parede
// interna pertence à sala e a face x = 1.06, ao quarto).
int Comodo(vec4 p)
{
    if (p.x < -6.0 || p.x > 6.0 || p.z < -4.0 || p.z > 4.0)
        return 0;
    if (p.x < 1.0)
        return 1;
    return (p.z < 1.0) ? 2 : 3;
}

// Névoa: objetos distantes se misturam com a cor do céu
uniform vec3 fog_color;

// Televisão
uniform float time;
uniform int   tv_on;

// Imagens de textura (ordem de carregamento em main.cpp). Todas são da
// coleção hand-painted do OpenGameArt.org (veja data/FONTES.txt).
// As 7 texturas pequenas (128x128) que se repetem pela casa ficam juntas em
// um texture array: ocupam uma unidade de textura só, o que deixa espaço
// para o shadow map sem passar do limite de 16 unidades do OpenGL 3.3.
uniform sampler2DArray TexturasCasa;
#define CASA_PISO_MADEIRA    0.0 // piso de madeira (tábuas)
#define CASA_PISO_PEDRA      1.0 // piso do banheiro (pedra)
#define CASA_PAREDE          2.0 // parede interna
#define CASA_TIJOLO          3.0 // tijolo
#define CASA_MADEIRA         4.0 // madeira escura dos móveis
#define CASA_TECIDO_VERMELHO 5.0 // tecido vermelho (sofá, cama)
#define CASA_TECIDO_BRANCO   6.0 // tecido branco (travesseiros, roupa, cúpula)
vec4 TexCasa(float camada, vec2 uv)
{
    return texture(TexturasCasa, vec3(uv, camada));
}

uniform sampler2D TextureImage6; // grama
uniform sampler2D TextureImage7; // pedra (calçada)
uniform sampler2D TextureImage8; // árvore (folhagem, fundo azul)
uniform sampler2D TextureImage10; // pele da personagem (rosto pintado, batom)
uniform sampler2D TextureImage11; // cabelo da personagem (tons de cinza)
uniform sampler2D TextureImage12; // olhos da personagem
uniform sampler2D TextureImage13; // vestido da personagem
uniform sampler2D TextureImage14; // sandálias da personagem

// Texturas da corrida: camadas de um único texture array (veja
// LoadTextureArray em main.cpp), amostradas com vec3(u, v, camada). As
// camadas 1 a 7 são mapas de detalhe em tons de cinza (média 0.5) que são
// multiplicados pela cor do objeto (base_color), então a mesma imagem serve
// para carros e objetos de cores diferentes.
uniform sampler2DArray TexturasCorrida;
#define CAMADA_PISTA    0.0
#define CAMADA_LATARIA  1.0
#define CAMADA_BORRACHA 2.0
#define CAMADA_PLASTICO 3.0
#define CAMADA_MADEIRA  4.0
#define CAMADA_TELHA    5.0
#define CAMADA_CONCRETO 6.0
#define CAMADA_ACO      7.0
#define CAMADA_PENUGEM  8.0
#define CAMADA_REBOCO   9.0
#define CAMADA_TABUAS   10.0
#define CAMADA_CASCA    11.0
#define CAMADA_FOLHAS   12.0
#define CAMADA_ROCHA    13.0
#define CAMADA_PAPELAO  14.0
#define CAMADA_PIZZA    15.0

out vec4 color;

#define M_PI   3.14159265358979323846
#define M_PI_2 1.57079632679489661923

// Projeção planar escolhida pelo eixo dominante da normal (em coordenadas do
// modelo). Para as caixas (cube.obj) isso dá uma projeção planar por face.
// Multiplicamos pela escala da peça para obter coordenadas em metros, e
// dividimos pelo tamanho (em metros) que uma repetição da imagem deve ocupar.
vec2 ProjecaoPlanar(float metros_por_repeticao)
{
    vec3 p = position_model.xyz * object_scale;
    vec3 a = abs(normal_model.xyz);
    vec2 uv;
    if (a.x >= a.y && a.x >= a.z)      uv = p.zy;
    else if (a.y >= a.x && a.y >= a.z) uv = p.xz;
    else                               uv = p.xy;
    return uv / metros_por_repeticao;
}

// Cor do objeto (base_color) com os detalhes de uma camada da corrida. A
// imagem é guardada no tamanho da pista (não quadrada), mas como as
// coordenadas estão em metros nos dois eixos ela aparece com a proporção
// original.
vec3 CorTingida(float camada, float metros_por_repeticao)
{
    vec3 detalhe = texture(TexturasCorrida, vec3(ProjecaoPlanar(metros_por_repeticao), camada)).rgb;
    return base_color * 2.0 * detalhe;
}

// --- Sombras (shadow mapping; veja sombras.h) --------------------------------
// passo_sombra = desenhando do ponto de vista do sol (só a profundidade
// importa). sombra_ativa = ler o mapa no desenho normal (desligado na
// corrida e com a tecla G).
uniform bool passo_sombra;
uniform int  sombra_ativa;
uniform mat4 matriz_sombra;   // mundo -> espaço de recorte do sol
uniform float texel_sombra;   // lado de um texel do mapa, em metros
uniform sampler2DShadow MapaSombra;

// Quanto do sol chega ao ponto p (0 = sombra, 1 = sol direto). n = normal e
// l = direção do sol, os dois normalizados.
float Sombra(vec4 p, vec4 n, vec4 l)
{
    if (sombra_ativa == 0)
        return 1.0;

    // "Normal offset": consulta o mapa num ponto levemente deslocado para
    // fora da superfície (mais quando o sol bate rasante), o que evita que
    // a superfície faça sombra nela mesma
    float cos_l = clamp(dot(n, l), 0.0, 1.0);
    vec4  q = p + n * texel_sombra * (1.5 + 3.0 * (1.0 - cos_l));

    // Ortográfica: w = 1, não precisa dividir. NDC [-1, 1] -> [0, 1]
    vec3 c = (matriz_sombra * q).xyz * 0.5 + 0.5;
    if (c.z > 1.0)
        return 1.0;

    // PCF: média de 3x3 comparações vizinhas (cada uma ainda é filtrada
    // bilinearmente pela GPU), para a borda da sombra não ficar serrilhada
    vec2  t = 1.0 / vec2(textureSize(MapaSombra, 0));
    float luz = 0.0;
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j)
            luz += texture(MapaSombra, vec3(c.xy + vec2(i, j) * t, c.z - 0.00002));
    luz /= 9.0;

    // Some aos poucos perto da borda do mapa, em vez de acabar num corte
    vec2  borda = min(c.xy, 1.0 - c.xy);
    float fade  = smoothstep(0.0, 0.06, min(borda.x, borda.y));
    return mix(1.0, luz, fade);
}

// --- Reflexo do céu (environment mapping) ------------------------------------
// Os mesmos panoramas do domo do céu (veja shader_ceu_fragment.glsl), lidos
// na direção refletida r = reflect(-v, n). Usado na lataria, nos vidros e na
// pista molhada, com o termo de Fresnel de Schlick: a superfície reflete
// pouco vista de frente e muito vista de lado.
uniform sampler2DArray TexturasCeu;
uniform vec3  ceu_pesos;
uniform vec3  ceu_giros;
uniform vec3  ceu_horizonte; // sRGB
uniform float ceu_nevoa;
uniform float pista_molhada; // 1 na chuva da corrida

vec3 CorDoCeu(vec3 d)
{
    vec3 horizonte = pow(ceu_horizonte, vec3(2.2));
    vec3 ceu = vec3(0.0);
    for (int k = 0; k < 3; ++k)
    {
        float peso = (k == 0) ? ceu_pesos.x : (k == 1) ? ceu_pesos.y : ceu_pesos.z;
        if (peso <= 0.0)
            continue;
        float giro = (k == 0) ? ceu_giros.x : (k == 1) ? ceu_giros.y : ceu_giros.z;
        float u = atan(d.z, d.x) / (2.0 * M_PI) + giro;
        float v = max(k == 1 ? 0.1 : 0.0, asin(clamp(d.y, 0.0, 1.0)) / (0.5 * M_PI));
        ceu += peso * textureLod(TexturasCeu, vec3(u, v, float(k)), 0.0).rgb;
    }
    float h = smoothstep(mix(-0.02, 0.10, ceu_pesos.y), mix(0.18, 0.32, ceu_pesos.y), d.y); // como no domo
    vec3 cor = mix(horizonte, ceu, h * (1.0 - ceu_nevoa));
    // Abaixo do horizonte o reflexo é do chão: escuro e da cor da névoa
    return mix(cor, 0.25 * horizonte, smoothstep(0.0, -0.35, d.y));
}

// Mistura o reflexo do céu na cor "cor". F0 = refletância vista de frente.
vec3 ComReflexo(vec3 cor, vec4 n, vec4 v, float F0, float intensidade)
{
    float cos_v = max(0.0, dot(n.xyz, v.xyz));
    float F = F0 + (1.0 - F0) * pow(1.0 - cos_v, 5.0);
    vec3 r = reflect(-v.xyz, n.xyz);
    return mix(cor, CorDoCeu(r), clamp(F * intensidade, 0.0, 1.0));
}

// true se x é NaN ou infinito, olhando os bits do float (o compilador do
// shader pode "otimizar" isnan(x) assumindo que NaN não existe)
bool Invalido(float x)
{
    return (floatBitsToUint(x) & 0x7F800000u) == 0x7F800000u;
}

// Ruído simples para texturas procedurais
float Hash(vec3 p)
{
    return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
}

void main()
{
    // Passo do mapa de sombra: a cor não é gravada (o framebuffer só tem
    // profundidade). Só as folhas das árvores precisam do teste da textura,
    // para a sombra ter o formato da copa e não de um retângulo.
    if (passo_sombra)
    {
        if (object_id == MAT_FOLHAGEM)
        {
            vec3 k = texture(TextureImage8, texcoords).rgb;
            if (k.b > k.g + 0.02 && k.b > k.r + 0.05)
                discard;
        }
        color = vec4(1.0);
        return;
    }

    vec4 camera_position = inverse(view) * vec4(0.0, 0.0, 0.0, 1.0);

    vec4 p = position_world;
    vec4 n = normalize(normal);
    if (Invalido(n.x) || Invalido(n.y) || Invalido(n.z)) // normal nula ou NaN: evita pontos pretos
        n = vec4(0.0, 1.0, 0.0, 0.0);
    vec4 v = normalize(camera_position - p);

    // Propriedades do material
    vec3  Kd = vec3(0.0);   // refletância difusa (vem da textura)
    vec3  Ks = vec3(0.0);   // refletância especular
    float q  = 1.0;         // expoente especular
    vec3  emissao = vec3(0.0);
    int   modelo = 0;       // 0 = Lambert, 1 = Blinn-Phong, 2 = Gouraud, 3 = emissivo
    bool  dupla_face = false;

    if (object_id == MAT_PISO_MADEIRA)
    {
        Kd = TexCasa(CASA_PISO_MADEIRA, ProjecaoPlanar(1.2)).rgb;
        modelo = 0;
    }
    else if (object_id == MAT_PISO_AZULEJO)
    {
        Kd = TexCasa(CASA_PISO_PEDRA, ProjecaoPlanar(0.8)).rgb;
        modelo = 0;
    }
    else if (object_id == MAT_PAREDE_INTERNA)
    {
        Kd = TexCasa(CASA_PAREDE, ProjecaoPlanar(1.5)).rgb * vec3(1.30, 1.20, 1.00); // tom creme
        modelo = 0;
    }
    else if (object_id == MAT_PAREDE_TIJOLO)
    {
        Kd = TexCasa(CASA_TIJOLO, ProjecaoPlanar(1.2)).rgb;
        modelo = 0;
    }
    else if (object_id == MAT_MADEIRA)
    {
        Kd = TexCasa(CASA_MADEIRA, ProjecaoPlanar(0.8)).rgb;
        Ks = vec3(0.25); q = 25.0; modelo = 1;
    }
    else if (object_id == MAT_TECIDO)
    {
        Kd = TexCasa(CASA_TECIDO_VERMELHO, ProjecaoPlanar(0.4)).rgb;
        modelo = 0;
    }
    else if (object_id == MAT_TECIDO_CLARO)
    {
        Kd = TexCasa(CASA_TECIDO_BRANCO, ProjecaoPlanar(0.4)).rgb * 0.95;
        modelo = 0;
    }
    else if (object_id == MAT_CERAMICA)
    {
        // Textura procedural: branco com pequenas manchas aleatórias
        vec3 cel = floor(position_model.xyz * object_scale * 80.0);
        Kd = vec3(0.85, 0.86, 0.84) * (0.93 + 0.07 * Hash(cel));
        Ks = vec3(0.6); q = 80.0; modelo = 1;
    }
    else if (object_id == MAT_METAL)
    {
        // Textura procedural: metal escovado (listras finas horizontais)
        float y = position_model.y * object_scale.y;
        float listras = 0.5 + 0.5 * sin(y * 900.0 + 3.0 * Hash(vec3(floor(y * 300.0))));
        Kd = vec3(0.55, 0.57, 0.60) * (0.9 + 0.1 * listras);
        Ks = vec3(0.7); q = 50.0; modelo = 1;
    }
    else if (object_id == MAT_GRAMA)
    {
        // Gramado repetido com GL_REPEAT ao longo do terreno
        Kd = texture(TextureImage6, ProjecaoPlanar(1.5)).rgb;
        modelo = 0;
    }
    else if (object_id == MAT_PEDRA)
    {
        Kd = texture(TextureImage7, ProjecaoPlanar(1.2)).rgb;
        modelo = 0;
    }
    else if (object_id == MAT_FOLHAGEM)
    {
        // Billboard: imagem inteira da árvore em cada face do plano (UV do
        // cube.obj). O fundo azul da imagem é descartado.
        Kd = texture(TextureImage8, texcoords).rgb;
        if (Kd.b > Kd.g + 0.02 && Kd.b > Kd.r + 0.05)
            discard;
        modelo = 0;
        dupla_face = true;
    }
    else if (object_id == MAT_TELA)
    {
        // Vidro escuro e brilhante (Blinn-Phong). Ligada: imagem procedural
        // animada (faixas coloridas que se movem com o tempo).
        Kd = vec3(0.02);
        Ks = vec3(0.8); q = 120.0; modelo = 1;
        if (tv_on == 1)
        {
            vec2 uv = position_model.xy;
            float faixas = 0.5 + 0.5 * sin(uv.y * 40.0 - time * 3.0);
            vec3 cor = 0.5 + 0.5 * cos(time * 0.7 + vec3(0.0, 2.0, 4.0) + uv.x * 3.0);
            float linhas = 0.85 + 0.15 * sin(gl_FragCoord.y * 3.0);
            emissao = cor * (0.4 + 0.6 * faixas) * linhas * 0.8;
        }
    }
    else if (object_id == MAT_ESTATUA)
    {
        // Projeção planar XY normalizada pela bounding box (como no Lab 5),
        // com a textura de pedra
        float U = (position_model.x - bbox_min.x) / (bbox_max.x - bbox_min.x);
        float V = (position_model.y - bbox_min.y) / (bbox_max.y - bbox_min.y);
        Kd = texture(TextureImage7, vec2(U, V)).rgb;
        Ks = vec3(0.3); modelo = 2;
    }
    else if (object_id == MAT_LAMPADA)
    {
        // Projeção esférica (como no Lab 5) da textura de tecido: cúpula
        vec4 c = (bbox_min + bbox_max) / 2.0;
        vec4 d = position_model - c;
        float U = (atan(d.x, d.z) + M_PI) / (2.0 * M_PI);
        float V = (asin(d.y / length(d)) + M_PI_2) / M_PI;
        Kd = TexCasa(CASA_TECIDO_BRANCO, vec2(U, V) * 2.0).rgb * vec3(1.0, 0.85, 0.6);
        modelo = 3;
    }
    else if (object_id == MAT_PELE)
    {
        // Pele da personagem: textura do modelo (rosto, mãos), mapeada pelas
        // coordenadas UV do próprio modelo
        Kd = texture(TextureImage10, texcoords).rgb;
        Ks = vec3(0.12); q = 20.0; modelo = 1;
    }
    else if (object_id == MAT_CAMISA)
    {
        // Tecido tingido de azul
        Kd = TexCasa(CASA_TECIDO_BRANCO, ProjecaoPlanar(0.25)).rgb * vec3(0.20, 0.62, 0.55); // camiseta verde-água
        modelo = 0;
    }
    else if (object_id == MAT_CALCA)
    {
        // Calça jeans: tecido tingido de azul escuro
        Kd = TexCasa(CASA_TECIDO_BRANCO, ProjecaoPlanar(0.25)).rgb * vec3(0.16, 0.22, 0.42);
        modelo = 0;
    }
    else if (object_id == MAT_PLANTA)
    {
        // Folhas do vaso de planta: textura de grama em escala pequena
        Kd = texture(TextureImage6, ProjecaoPlanar(0.25)).rgb * vec3(0.8, 1.1, 0.7);
        modelo = 0;
        dupla_face = true;
    }
    else if (object_id == MAT_CABELO)
    {
        // Cabelo (e sobrancelhas): a textura do modelo vem em tons de cinza
        // (as mechas); tingimos de castanho escuro
        Kd = texture(TextureImage11, texcoords).rgb * vec3(0.55, 0.30, 0.16);
        Ks = vec3(0.25); q = 35.0; modelo = 1;
    }
    else if (object_id == MAT_OLHO)
    {
        // Olhos: textura da íris, com brilho especular forte (olho "molhado")
        Kd = texture(TextureImage12, texcoords).rgb;
        Ks = vec3(0.6); q = 90.0; modelo = 1;
    }
    else if (object_id == MAT_SAPATO)
    {
        // Sandálias de verniz vermelho: a textura do modelo vem em tons de
        // cinza (detalhes do couro); tingimos de vermelho, com brilho forte
        Kd = texture(TextureImage14, texcoords).rgb * vec3(0.85, 0.06, 0.07);
        Ks = vec3(0.5); q = 60.0; modelo = 1;
    }
    else if (object_id == MAT_VESTIDO)
    {
        // Vestido: textura do próprio modelo (UV). O tecido é uma superfície
        // só, desenhada sem back-face culling: do lado de dentro, invertemos
        // a normal para a iluminação ficar correta.
        Kd = texture(TextureImage13, texcoords).rgb;
        Ks = vec3(0.05); q = 10.0; modelo = 1;
        if (dot(n, v) < 0.0)
            n = -n;
    }
    else if (object_id == MAT_SOMBRA)
    {
        // Sombra de contato: disco escuro e semitransparente embaixo dos
        // objetos (esfera achatada). Mais escura no centro, some na borda.
        float r = length(position_model.xz);
        float alfa = 0.45 * (1.0 - smoothstep(0.35, 1.0, r));
        // Some junto com o resto da cena na neblina (senão o disco preto
        // fica "boiando" no chão onde os objetos já sumiram)
        float dist = length(camera_position - p);
        float nevoa = (fog.a > 0.0) ? 1.0 - exp(-(dist * fog.a) * (dist * fog.a))
                                    : smoothstep(25.0, 70.0, dist);
        color = vec4(0.0, 0.0, 0.0, alfa * (1.0 - nevoa));
        return;
    }
    else if (object_id == MAT_PARTICULA)
    {
        // Billboard (plane.obj, de -1 a 1 em XZ): disco com a borda suave
        float r    = length(position_model.xz);
        float alfa = particula.x * (1.0 - smoothstep(particula.z, 1.0, r));
        if (alfa < 0.004)
            discard;
        vec3 cor = base_color;
        if (particula.y > 0.5) // fumaça e vapor: luz ambiente + um pouco do sol
            cor *= ambient_color * 1.6 + sun_color * 0.55;
        // Névoa, como no resto da cena
        float dist  = length(camera_position - p);
        float nevoa = (fog.a > 0.0) ? 1.0 - exp(-(dist * fog.a) * (dist * fog.a))
                                    : smoothstep(25.0, 70.0, dist);
        vec3 cor_nevoa = (fog.a > 0.0) ? fog.rgb : pow(fog_color, vec3(2.2));
        cor = mix(cor, cor_nevoa, nevoa);
        color = vec4(pow(cor, vec3(1.0 / 2.2)), alfa * (1.0 - 0.7 * nevoa));
        return;
    }
    else if (object_id == MAT_ASFALTO)
    {
        // Textura procedural: asfalto com grãos finos e manchas maiores.
        // Usa as coordenadas do MUNDO, então blocos vizinhos da estrada
        // "emendam" sem costura.
        vec2 w = position_world.xz;
        float grao   = Hash(vec3(mod(floor(w * 25.0), 997.0), 0.0));
        float mancha = Hash(vec3(mod(floor(w * 1.5), 997.0), 1.0));
        Kd = vec3(0.16, 0.165, 0.17) * (0.80 + 0.25 * grao) * (0.90 + 0.15 * mancha);
        Ks = vec3(0.06); q = 8.0; modelo = 1;
    }
    else if (object_id == MAT_PISTA)
    {
        // Pista da corrida: textura de estrada com 3 faixas já pintadas
        // (estrada_3faixas.png, 376 x 512 px). Como no asfalto, usamos as
        // coordenadas do MUNDO (x atravessa a pista, z vai ao longo dela),
        // então os blocos da estrada emendam sem costura.
        // Na imagem, as linhas de borda estão nas colunas 21 e 353, que
        // devem cair em x = -3.9 e x = +3.9 (MEIA_PISTA em corrida.cpp):
        // 332 px / 7.8 m = 42.56 px por metro, centro (x = 0) na coluna 187.
        // A imagem se repete a cada 512 / 42.56 = 12 m ao longo da pista.
        const float PX_POR_METRO = 42.56;
        vec2 w = position_world.xz;
        vec2 uv = vec2((187.0 + w.x * PX_POR_METRO) / 376.0,
                       w.y * PX_POR_METRO / 512.0);
        // Perto da câmera a imagem é ampliada (cada texel ocupa vários
        // pixels) e o filtro bilinear borra as linhas finas (a linha branca
        // da borda tem 1 texel). Filtro "bilinear nítido": dentro de cada
        // texel a cor é constante, e a transição para o vizinho ocupa só ~1
        // pixel da tela (antialiasing). Longe (texel menor que um pixel) não
        // muda nada. textureGrad usa as derivadas originais, para o mipmap e
        // a filtragem anisotrópica continuarem corretos.
        vec2 tam = vec2(textureSize(TexturasCorrida, 0).xy);
        vec2 px  = uv * tam - 0.5;
        vec2 ini = floor(px);
        vec2 fr  = px - ini;
        vec2 tpp = min(fwidth(px), vec2(1.0)); // texels por pixel (<= 1: ampliando)
        fr = clamp((fr - 0.5) / max(tpp, vec2(1e-3)) + 0.5, 0.0, 1.0);
        vec2 uv_nitido = (ini + fr + 0.5) / tam;
        Kd = textureGrad(TexturasCorrida, vec3(uv_nitido, CAMADA_PISTA), dFdx(uv), dFdy(uv)).rgb;
        Ks = vec3(0.06); q = 8.0; modelo = 1;
    }
    else if (object_id == MAT_FAIXA)
    {
        // Tinta branca levemente gasta
        vec2 w = position_world.xz;
        Kd = vec3(0.85, 0.85, 0.80) * (0.88 + 0.12 * Hash(vec3(mod(floor(w * 30.0), 997.0), 2.0)));
        modelo = 0;
    }
    else if (object_id == MAT_LATARIA)
    {
        // Pintura automotiva: cor do carro com riscos e desgaste (textura)
        // e brilho especular forte de verniz (Blinn-Phong)
        Kd = CorTingida(CAMADA_LATARIA, 2.5);
        Ks = vec3(0.7); q = 90.0; modelo = 1;
    }
    else if (object_id == MAT_PNEU)
    {
        // Borracha: quase sem brilho
        Kd = CorTingida(CAMADA_BORRACHA, 0.35);
        Ks = vec3(0.04); q = 8.0; modelo = 1;
    }
    else if (object_id == MAT_PLASTICO)
    {
        Kd = CorTingida(CAMADA_PLASTICO, 0.6);
        Ks = vec3(0.25); q = 30.0; modelo = 1;
    }
    else if (object_id == MAT_MADEIRA_PINTADA)
    {
        Kd = CorTingida(CAMADA_MADEIRA, 1.0);
        Ks = vec3(0.08); q = 10.0; modelo = 1;
    }
    else if (object_id == MAT_TELHA)
    {
        Kd = CorTingida(CAMADA_TELHA, 1.6);
        Ks = vec3(0.10); q = 12.0; modelo = 1;
    }
    else if (object_id == MAT_CONCRETO)
    {
        Kd = CorTingida(CAMADA_CONCRETO, 1.2);
        Ks = vec3(0.04); q = 6.0; modelo = 1;
    }
    else if (object_id == MAT_ACO)
    {
        Kd = CorTingida(CAMADA_ACO, 1.0);
        Ks = vec3(0.55); q = 40.0; modelo = 1;
    }
    else if (object_id == MAT_PENUGEM)
    {
        // Pássaros: penugem macia, quase sem brilho
        Kd = CorTingida(CAMADA_PENUGEM, 0.15);
        Ks = vec3(0.05); q = 8.0; modelo = 1;
    }
    else if (object_id == MAT_REBOCO)
    {
        Kd = CorTingida(CAMADA_REBOCO, 2.0);
        Ks = vec3(0.04); q = 8.0; modelo = 1;
    }
    else if (object_id == MAT_TABUAS)
    {
        Kd = CorTingida(CAMADA_TABUAS, 1.2);
        Ks = vec3(0.06); q = 10.0; modelo = 1;
    }
    else if (object_id == MAT_CASCA)
    {
        Kd = CorTingida(CAMADA_CASCA, 0.8);
        modelo = 0;
    }
    else if (object_id == MAT_FOLHAS)
    {
        // Folhagem: a luz "atravessa" as folhas (como em MAT_FOLHAGEM),
        // então a parte de trás da copa não fica totalmente escura
        Kd = CorTingida(CAMADA_FOLHAS, 0.9);
        modelo = 0; dupla_face = true;
    }
    else if (object_id == MAT_ROCHA)
    {
        Kd = CorTingida(CAMADA_ROCHA, 0.9);
        Ks = vec3(0.05); q = 8.0; modelo = 1;
    }
    else if (object_id == MAT_PAPELAO)
    {
        Kd = CorTingida(CAMADA_PAPELAO, 0.4);
        Ks = vec3(0.03); q = 6.0; modelo = 1;
    }
    else if (object_id == MAT_PIZZA)
    {
        // Fatia de pizza: uma placa fina (caixa) da qual o shader recorta a
        // fatia: um triângulo com a ponta em z = -L/2 e a borda redonda em
        // z = +L/2 (L = comprimento da caixa). A foto da pizza inteira é
        // mapeada com a ponta no centro dela. As mordidas tiram a parte da
        // ponta: base_color.r = fração já comida.
        vec2  f  = position_model.xz * object_scale.xz; // metros, a partir do centro da caixa
        float L  = object_scale.z;
        float r  = f.y + 0.5 * L;                       // distância da ponta ao longo da fatia
        float abertura = 0.5 * object_scale.x / L;      // tangente da meia abertura da fatia
        float mordida  = base_color.r;
        // Mordida com a borda ondulada (marca dos dentes)
        float dentes = 0.015 * sin(f.x * 140.0);
        if (length(vec2(f.x, r)) > L || abs(f.x) > r * abertura || r < mordida * L + dentes)
            discard;
        // Centro e raio da pizza na foto (medidos no mapa de opacidade)
        vec2 uv = vec2(0.51, 0.50) + vec2(f.x, r) * (0.46 / L);
        Kd = texture(TexturasCorrida, vec3(uv, CAMADA_PIZZA)).rgb;
        Ks = vec3(0.12); q = 20.0; modelo = 1;
    }
    else if (object_id == MAT_VIDRO)
    {
        // Vidro liso: cor sólida, reflexo especular forte e concentrado, e
        // um leve reflexo do céu nas superfícies viradas para cima
        Kd = base_color * (0.85 + 0.35 * max(0.0, n.y));
        Ks = vec3(0.9); q = 140.0; modelo = 1;
    }
    else if (object_id == MAT_MOEDA)
    {
        // Ouro: Blinn-Phong com especular amarelado, um leve brilho próprio
        // e um aro mais escuro (raio medido no plano XY do modelo da esfera)
        float r = length(position_model.xy);
        float aro = (r > 0.78 && r < 0.88) ? 0.6 : 1.0;
        Kd = vec3(1.0, 0.75, 0.18) * aro;
        Ks = vec3(1.0, 0.9, 0.5); q = 40.0; modelo = 1;
        emissao = vec3(0.55, 0.38, 0.05) * aro;
    }
    else if (object_id == MAT_PINTURA)
    {
        Kd = base_color;
        modelo = 0;
    }
    else if (object_id == MAT_UI)
    {
        // Cor sólida, sem iluminação: a cor vem do uniform "highlight"
        // (menus 2D e marcador do destino no chão)
        Kd = vec3(1.0);
        modelo = 3;
    }

    vec3 cor;

    if (modelo == 2)
    {
        // Gouraud: iluminação já calculada por vértice e interpolada
        cor = Kd * gouraud_diffuse + Ks * gouraud_specular;
    }
    else if (modelo == 3)
    {
        // Emite luz própria, não depende das outras fontes
        cor = Kd * 1.3;
    }
    else
    {
        // Planos de folhagem são vistos dos dois lados
        if (dupla_face && dot(n, v) < 0.0)
            n = -n;

        // Sol ou lua (luz direcional)
        vec4  ls = normalize(sun_direction);
        float difuso_sol = max(0.0, dot(n, ls));

        // Folhagem: os planos são finos e quase verticais; a luz "atravessa"
        // as folhas, então suavizamos o termo de Lambert (wrap lighting)
        if (dupla_face)
            difuso_sol = 0.45 + 0.55 * difuso_sol;

        // Algo entre o ponto e o sol? (shadow mapping)
        float sombra = Sombra(p, n, ls);
        difuso_sol *= sombra;

        // Lâmpadas (luzes pontuais com atenuação pela distância): soma a
        // contribuição difusa e especular de cada luminária acesa
        vec3 difuso_lamps = vec3(0.0);
        vec3 esp_lamps    = vec3(0.0);
        int comodo = Comodo(p);
        for (int i = 0; i < lamp_count; ++i)
        {
            // Na casa, uma parede no meio bloqueia a luz. Na corrida (neblina
            // ligada) não há cômodos: faróis e postes iluminam tudo.
            if (fog.a == 0.0 && Comodo(lamp_position[i]) != comodo)
                continue;
            vec4  dl  = vec4(lamp_position[i].xyz, 1.0) - p;
            float d   = length(dl);
            float att = lamp_position[i].w / (1.0 + 0.7 * d * d); // w = intensidade
            // Postes da rua (intensidade > 1.5): a luz sai em um cone para
            // baixo, que forma um círculo de luz no chão em volta do poste
            if (lamp_position[i].w > 1.5)
                att *= smoothstep(0.5, 0.82, dl.y / d); // dl aponta para a lâmpada (acima): cos(60) a cos(35 graus)
            vec4  ll  = dl / d;
            float difuso_lamp = max(0.0, dot(n, ll));
            difuso_lamps += lamp_color * att * difuso_lamp;
            if (modelo == 1 && difuso_lamp > 0.0)
            {
                vec4 hl = normalize(ll + v);
                esp_lamps += lamp_color * att * pow(max(0.0, dot(n, hl)), q);
            }
        }

        // Faróis (holofotes): cone de ~25 graus, com a borda suave
        for (int i = 0; i < farol_count; ++i)
        {
            vec4  dl = vec4(farol_pos[i].xyz, 1.0) - p;
            float d  = length(dl);
            vec4  ll = dl / d;
            float cone = smoothstep(0.90, 0.975, dot(-ll, farol_dir)); // cos(25) a cos(13 graus)
            float att  = farol_pos[i].w * cone / (1.0 + 0.012 * d * d);
            float dif  = max(0.0, dot(n, ll));
            difuso_lamps += farol_color * att * dif;
            if (modelo == 1 && dif > 0.0)
                esp_lamps += farol_color * att * pow(max(0.0, dot(n, normalize(ll + v))), q);
        }

        // Luz ambiente "hemisférica": superfícies viradas para cima recebem
        // mais luz do céu do que as viradas para baixo
        vec3 ambiente = ambient_color * (0.8 + 0.2 * n.y);

        // Termo difuso de Lambert + termo ambiente
        cor = Kd * (ambiente + sun_color * difuso_sol + difuso_lamps);

        if (modelo == 1)
        {
            // Blinn-Phong: soma o termo especular (vetor "half-way" h)
            vec4 hs = normalize(ls + v);
            float esp_sol = (difuso_sol > 0.0) ? sombra * pow(max(0.0, dot(n, hs)), q) : 0.0;
            cor += Ks * (sun_color * esp_sol + esp_lamps);
        }

        cor += emissao;

        // Reflexo do céu: verniz da lataria, vidros e asfalto molhado
        if (object_id == MAT_LATARIA)
            cor = ComReflexo(cor, n, v, 0.05, 0.9);
        else if (object_id == MAT_VIDRO)
            cor = ComReflexo(cor, n, v, 0.08, 1.0);
        else if (object_id == MAT_PISTA && pista_molhada > 0.5)
            cor = ComReflexo(cor, n, v, 0.03, 0.85);
    }

    // Destaque: mistura a cor com a cor do destaque. Nos objetos com cor
    // própria (MAT_UI: faróis, lanternas, lâmpadas acesas, menus) é ela que
    // define a cor; por isso a névoa vem DEPOIS, para luzes distantes
    // também sumirem na névoa (e não ficarem "soltas" no céu).
    cor = mix(cor, highlight.rgb, highlight.a);

    // Luzes (faróis, postes, janelas acesas) mais fortes que o branco na
    // cena, para o bloom; na interface 2D, emissao_hdr = 1
    if (object_id == MAT_UI)
        cor *= emissao_hdr;

    // Neblina da corrida: exponencial quadrática; quanto mais longe da
    // câmera, mais a cor se aproxima da cor do céu (esconde o fim da estrada)
    if (fog.a > 0.0)
    {
        float d = length(camera_position - p);
        float f = 1.0 - exp(-(d * fog.a) * (d * fog.a));
        cor = mix(cor, fog.rgb, f);
    }
    // Névoa da casa: a partir de ~25 m, a cor vai se misturando com a do
    // céu. (A interface 2D é desenhada com view = identidade: fica a menos de
    // 1 m da "câmera" e não recebe névoa.)
    else
    {
        float dist = length(camera_position - p);
        float nevoa = smoothstep(25.0, 70.0, dist);
        cor = mix(cor, pow(fog_color, vec3(2.2)), nevoa); // céu está em sRGB
    }

    color.rgb = cor;
    color.a = 1.0;

    // Correção gamma, considerando monitor sRGB.
    color.rgb = pow(color.rgb, vec3(1.0, 1.0, 1.0) / 2.2);
}
