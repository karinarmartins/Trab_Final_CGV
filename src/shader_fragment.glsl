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
<<<<<<< refs/remotes/origin/evento_carro
#define MAT_ASFALTO        19
#define MAT_FAIXA          20
#define MAT_LATARIA        21
#define MAT_MOEDA          22
#define MAT_PINTURA        23
=======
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
>>>>>>> local
uniform int object_id;

// Cor base de MAT_LATARIA e MAT_PINTURA (carros, cones, placas...), em
// espaço linear
uniform vec3 base_color;

// Neblina (evento bônus): rgb = cor da neblina (espaço linear), a = densidade.
// a = 0 desliga a neblina (cena da casa).
uniform vec4 fog;

// Tamanho real (em metros) da peça sendo desenhada. Usado para repetir a
// textura conforme o tamanho, em vez de esticar a imagem.
uniform vec3 object_scale;

// Destaque (modo decoração / interface): rgb = cor, a = intensidade
uniform vec4 highlight;

// Parâmetros da axis-aligned bounding box (AABB) do modelo
uniform vec4 bbox_min;
uniform vec4 bbox_max;

// Fontes de luz. Sol e ambiente mudam com a hora do dia (veja cena.cpp).
uniform vec4 sun_direction; // sentido do ponto para o sol (luz direcional)
uniform vec3 sun_color;
uniform vec3 ambient_color;
uniform vec4 lamp_position; // posição da lâmpada (luz pontual)
uniform vec3 lamp_color;    // preto = lâmpada apagada

// Televisão
uniform float time;
uniform int   tv_on;

// Imagens de textura (ordem de carregamento em main.cpp)
uniform sampler2D TextureImage0; // piso de madeira
uniform sampler2D TextureImage1; // azulejo
uniform sampler2D TextureImage2; // reboco pintado
uniform sampler2D TextureImage3; // tijolo
uniform sampler2D TextureImage4; // madeira dos móveis
uniform sampler2D TextureImage5; // tecido
uniform sampler2D TextureImage6; // grama
uniform sampler2D TextureImage7; // pedra (calçada)
uniform sampler2D TextureImage8; // árvore (folhagem, fundo azul)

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

// Ruído simples para texturas procedurais
float Hash(vec3 p)
{
    return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
}

void main()
{
    vec4 camera_position = inverse(view) * vec4(0.0, 0.0, 0.0, 1.0);

    vec4 p = position_world;
    vec4 n = normalize(normal);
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
        Kd = texture(TextureImage0, ProjecaoPlanar(1.5)).rgb;
        modelo = 0;
    }
    else if (object_id == MAT_PISO_AZULEJO)
    {
        Kd = texture(TextureImage1, ProjecaoPlanar(1.0)).rgb;
        modelo = 0;
    }
    else if (object_id == MAT_PAREDE_INTERNA)
    {
        Kd = texture(TextureImage2, ProjecaoPlanar(2.0)).rgb * vec3(1.0, 0.95, 0.85);
        modelo = 0;
    }
    else if (object_id == MAT_PAREDE_TIJOLO)
    {
        Kd = texture(TextureImage3, ProjecaoPlanar(1.5)).rgb;
        modelo = 0;
    }
    else if (object_id == MAT_MADEIRA)
    {
        Kd = texture(TextureImage4, ProjecaoPlanar(1.0)).rgb;
        Ks = vec3(0.25); q = 25.0; modelo = 1;
    }
    else if (object_id == MAT_TECIDO)
    {
        Kd = texture(TextureImage5, ProjecaoPlanar(0.5)).rgb;
        modelo = 0;
    }
    else if (object_id == MAT_TECIDO_CLARO)
    {
        Kd = mix(texture(TextureImage5, ProjecaoPlanar(0.5)).rgb, vec3(0.9), 0.75);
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
        Kd = mix(texture(TextureImage5, vec2(U, V)).rgb, vec3(1.0, 0.85, 0.6), 0.6);
        modelo = 3;
    }
    else if (object_id == MAT_PELE)
    {
        // Textura procedural: tom de pele com leve variação
        vec3 cel = floor(position_model.xyz * 40.0);
        Kd = vec3(0.80, 0.58, 0.45) * (0.95 + 0.05 * Hash(cel));
        Ks = vec3(0.1); q = 15.0; modelo = 1;
    }
    else if (object_id == MAT_CAMISA)
    {
        // Tecido tingido de azul
        Kd = texture(TextureImage5, ProjecaoPlanar(0.3)).rgb * vec3(0.35, 0.55, 1.1);
        modelo = 0;
    }
    else if (object_id == MAT_CALCA)
    {
        // Tecido escuro (calça, sapatos, cabelo)
        Kd = texture(TextureImage5, ProjecaoPlanar(0.3)).rgb * vec3(0.25, 0.22, 0.2);
        modelo = 0;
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

        // Lâmpada (luz pontual com atenuação pela distância)
        vec4  dl  = lamp_position - p;
        float d   = length(dl);
        float att = 1.0 / (1.0 + 0.7 * d * d);
        vec4  ll  = dl / d;
        float difuso_lamp = max(0.0, dot(n, ll));

        // Termo difuso de Lambert + termo ambiente
        cor = Kd * (ambient_color + sun_color * difuso_sol + lamp_color * att * difuso_lamp);

        if (modelo == 1)
        {
            // Blinn-Phong: soma o termo especular (vetor "half-way" h)
            vec4 hs = normalize(ls + v);
            vec4 hl = normalize(ll + v);
            float esp_sol  = (difuso_sol  > 0.0) ? pow(max(0.0, dot(n, hs)), q) : 0.0;
            float esp_lamp = (difuso_lamp > 0.0) ? pow(max(0.0, dot(n, hl)), q) : 0.0;
            cor += Ks * (sun_color * esp_sol + lamp_color * att * esp_lamp);
        }

        cor += emissao;
    }

    // Neblina exponencial quadrática: quanto mais longe da câmera, mais a cor
    // se aproxima da cor do céu (esconde o fim da estrada infinita)
    if (fog.a > 0.0)
    {
        float d = length(camera_position - p);
        float f = 1.0 - exp(-(d * fog.a) * (d * fog.a));
        cor = mix(cor, fog.rgb, f);
    }

    // Destaque: mistura a cor final com a cor do destaque
    cor = mix(cor, highlight.rgb, highlight.a);

    color.rgb = cor;
    color.a = 1.0;

    // Correção gamma, considerando monitor sRGB.
    color.rgb = pow(color.rgb, vec3(1.0, 1.0, 1.0) / 2.2);
}
