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
uniform vec4 lamp_position;  // posição da lâmpada (luz pontual)
uniform vec3 lamp_color;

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
        vec4 n = normalize(normal);
        vec4 v = normalize(camera_position - position_world);

        // Sol
        vec4 ls = normalize(sun_direction);
        vec4 hs = normalize(ls + v);
        gouraud_diffuse  += sun_color * max(0.0, dot(n, ls));
        gouraud_specular += sun_color * pow(max(0.0, dot(n, hs)), 30.0);

        // Lâmpada
        vec4  dl  = lamp_position - position_world;
        float d   = length(dl);
        float att = 1.0 / (1.0 + 0.7 * d * d);
        vec4  ll  = dl / d;
        vec4  hl  = normalize(ll + v);
        gouraud_diffuse  += lamp_color * att * max(0.0, dot(n, ll));
        gouraud_specular += lamp_color * att * pow(max(0.0, dot(n, hl)), 30.0);

        gouraud_diffuse += ambient_color;
    }
}
