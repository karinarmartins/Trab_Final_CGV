#version 330 core

// Atributos de vértice recebidos como entrada ("in") pelo Vertex Shader.
// Veja a função BuildTrianglesAndAddToVirtualScene() em "main.cpp".
layout (location = 0) in vec4 model_coefficients;
layout (location = 1) in vec4 normal_coefficients;
layout (location = 2) in vec2 texture_coefficients;

// Animação esquelética (só a personagem; veja esqueleto.cpp): índices dos
// até 4 ossos que influenciam o vértice e o peso de cada um
layout (location = 3) in vec4 bone_ids;
layout (location = 4) in vec4 bone_weights;
#define MAX_OSSOS 65
uniform bool skinned;
uniform mat4 bones[MAX_OSSOS]; // pose de repouso (bind) -> pose atual, por osso

// Matrizes computadas no código C++ e enviadas para a GPU
uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

// Material do objeto (mesmos valores de shader_fragment.glsl e cena.cpp)
#define MAT_ESTATUA 10
uniform int object_id;

// Fontes de luz (enviadas por Cena_Desenhar() em cena.cpp)
uniform vec4 sun_direction;  // sentido do ponto para o sol
uniform vec3 sun_color;
uniform vec3 ambient_color;
#define MAX_LAMPADAS 16       // mesmo valor de cena.h
uniform vec4 lamp_position[MAX_LAMPADAS]; // xyz = posição de cada lâmpada acesa (luz pontual), w = intensidade
uniform int  lamp_count;                  // quantas posições acima são válidas
uniform vec3 lamp_color;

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

// Sombras (veja shader_fragment.glsl e sombras.h). Na estátua, que é
// iluminada por vértice, a sombra também é consultada por vértice.
uniform int  sombra_ativa;
uniform mat4 matriz_sombra;
uniform float texel_sombra;
uniform sampler2DShadow MapaSombra;

float SombraVertice(vec4 p, vec4 n)
{
    if (sombra_ativa == 0)
        return 1.0;
    vec3 c = (matriz_sombra * (p + n * texel_sombra * 3.0)).xyz * 0.5 + 0.5;
    if (c.z > 1.0)
        return 1.0;
    return textureLod(MapaSombra, vec3(c.xy, c.z - 0.00002), 0.0); // fora do fragment shader, LOD explícito
}

// true se x é NaN ou infinito. Olha os bits do float (expoente todo em 1),
// porque o compilador do shader pode "otimizar" um teste como isnan(x) ou
// x > 0 assumindo que NaN não existe.
bool Invalido(float x)
{
    return (floatBitsToUint(x) & 0x7F800000u) == 0x7F800000u;
}

// Saídas interpoladas pelo rasterizador
out vec4 position_world;
out vec4 position_model;
out vec4 normal;
out vec4 normal_model;
out vec2 texcoords;

// Iluminação calculada por vértice (interpolação de Gouraud). Só é usada
// pela estátua; nos outros objetos a iluminação é feita por pixel.
out vec3 gouraud_diffuse;
out vec3 gouraud_specular;


void main()
{
    vec4 p = model_coefficients;
    vec4 n = normal_coefficients;

    if (skinned)
    {
        // Linear blend skinning: média das matrizes dos ossos do vértice,
        // ponderada pelos pesos
        mat4 S = bone_weights.x * bones[int(bone_ids.x)]
               + bone_weights.y * bones[int(bone_ids.y)]
               + bone_weights.z * bones[int(bone_ids.z)]
               + bone_weights.w * bones[int(bone_ids.w)];
        p = S * vec4(model_coefficients.xyz, 1.0);
        n = S * vec4(normal_coefficients.xyz, 0.0);
    }

    gl_Position = projection * view * model * p;

    position_world = model * p;
    position_model = p;

    normal = inverse(transpose(model)) * n;
    normal.w = 0.0;
    normal_model = n;
    normal_model.w = 0.0;

    texcoords = texture_coefficients;

    gouraud_diffuse  = vec3(0.0);
    gouraud_specular = vec3(0.0);

    if (object_id == MAT_ESTATUA)
    {
        // Modelo de Blinn-Phong avaliado nos VÉRTICES (Gouraud).
        vec4 camera_position = inverse(view) * vec4(0.0, 0.0, 0.0, 1.0);
        // (algumas normais da malha do coelho têm tamanho zero: normalize
        // daria NaN, que vira um ponto preto na tela)
        vec4 n = normalize(normal);
        if (Invalido(n.x) || Invalido(n.y) || Invalido(n.z))
            n = vec4(0.0, 1.0, 0.0, 0.0);
        vec4 v = normalize(camera_position - position_world);

        // Sol
        vec4 ls = normalize(sun_direction);
        vec4 hs = normalize(ls + v);
        float sombra = SombraVertice(position_world, n);
        gouraud_diffuse  += sun_color * sombra * max(0.0, dot(n, ls));
        gouraud_specular += sun_color * sombra * pow(max(0.0, dot(n, hs)), 30.0);

        // Lâmpadas
        int comodo = Comodo(position_world);
        for (int i = 0; i < lamp_count; ++i)
        {
            if (Comodo(lamp_position[i]) != comodo)
                continue; // parede no meio: a luz não chega
            vec4  dl  = vec4(lamp_position[i].xyz, 1.0) - position_world;
            float d   = length(dl);
            float att = lamp_position[i].w / (1.0 + 0.7 * d * d); // w = intensidade
            // Postes da rua (intensidade > 1.5): a luz sai em um cone para
            // baixo, que forma um círculo de luz no chão em volta do poste
            if (lamp_position[i].w > 1.5)
                att *= smoothstep(0.5, 0.82, dl.y / d); // dl aponta para a lâmpada (acima): cos(60) a cos(35 graus)
            vec4  ll  = dl / d;
            vec4  hl  = normalize(ll + v);
            gouraud_diffuse  += lamp_color * att * max(0.0, dot(n, ll));
            gouraud_specular += lamp_color * att * pow(max(0.0, dot(n, hl)), 30.0);
        }

        gouraud_diffuse += ambient_color;
    }
}
