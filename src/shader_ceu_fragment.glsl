#version 330 core

// Céu da casa: três panoramas equiretangulares (dia, entardecer e noite,
// fotos HDRI do ambientCG, CC0) em um texture array, misturados conforme a
// altura do sol. Veja DesenharCeu em main.cpp e
// tools/preparar_texturas_ambiente.py.

in vec3 direcao;

// Camadas: só a metade de cima de cada panorama (do horizonte, v = 0, ao
// zênite, v = 1), 2048 x 512
uniform sampler2DArray TexturasCeu;
#define CAMADA_DIA        0.0
#define CAMADA_ENTARDECER 1.0
#define CAMADA_NOITE      2.0

uniform vec3 pesos;        // peso de cada panorama (dia, entardecer, noite)
uniform vec3 giros;        // quanto cada panorama está girado (fração de volta)
uniform vec3 cor_horizonte; // cor do céu na névoa da cena (sRGB), veja Cena_CorCeu
uniform float nevoa;        // 0 = céu limpo, 1 = só a névoa (chuva e neblina na corrida)

out vec4 color;

#define M_PI 3.14159265358979323846

// "v_min": abaixo dessa elevação a foto mostra a paisagem do lugar onde foi
// tirada (copas de árvores no horizonte); ali repetimos a cor do céu logo
// acima dela (a névoa do horizonte cobre essa faixa)
vec3 Panorama(float camada, float giro, float v_min, vec3 d)
{
    // Coordenadas equiretangulares: u = azimute (uma volta), v = elevação.
    // Como u dá um salto de 1 para 0 no meio da imagem, as derivadas de
    // textura explodem nessa linha; usamos sempre o nível 0 do mipmap
    // (o céu aparece ampliado na tela, então o nível 0 é o certo).
    float u = atan(d.z, d.x) / (2.0 * M_PI) + giro;
    float v = max(v_min, asin(clamp(d.y, 0.0, 1.0)) / (0.5 * M_PI));
    return textureLod(TexturasCeu, vec3(u, v, camada), 0.0).rgb;
}

void main()
{
    vec3 d = normalize(direcao);

    vec3 ceu = vec3(0.0);
    if (pesos.x > 0.0) ceu += pesos.x * Panorama(CAMADA_DIA,        giros.x, 0.0, d);
    if (pesos.y > 0.0) ceu += pesos.y * Panorama(CAMADA_ENTARDECER, giros.y, 0.1, d);
    if (pesos.z > 0.0) ceu += pesos.z * Panorama(CAMADA_NOITE,      giros.z, 0.0, d);

    // Perto do horizonte (e abaixo dele) o céu vira a cor da névoa da cena,
    // para não haver uma "costura" entre o chão distante e o céu
    vec3 horizonte = pow(cor_horizonte, vec3(2.2)); // sRGB -> linear
    // (o panorama do entardecer repete a última linha de céu perto do
    // horizonte, o que vira riscos verticais: com ele, a faixa é mais larga)
    float h = smoothstep(mix(-0.02, 0.10, pesos.y), mix(0.18, 0.32, pesos.y), d.y);
    vec3 cor = mix(horizonte, ceu, h * (1.0 - nevoa));

    // Correção gamma (como em shader_fragment.glsl)
    color = vec4(pow(cor, vec3(1.0 / 2.2)), 1.0);
}
