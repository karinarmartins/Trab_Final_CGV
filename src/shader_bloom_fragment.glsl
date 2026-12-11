#version 330 core

// Passos do bloom (veja bloom.h), escolhidos por "modo":
//   0 = extrai o brilho: só o que passa do limiar (com transição suave)
//   1 = desfoque gaussiano de 9 amostras na direção "passo" (um texel)
//   2 = composição: cena + brilho desfocado

in vec2 uv;
out vec4 color;

uniform sampler2D imagem;
uniform sampler2D brilho;
uniform int   modo;
uniform vec2  passo;
uniform float limiar;
uniform float intensidade;

// Censura (mosaico): censura_regiao = centro x, y e raio do disco, e o lado
// de cada bloco, tudo em pixels da tela
uniform int  censura;
uniform vec4 censura_regiao;
uniform vec2 tela;

// Alguns pixels da cena podem sair como NaN (ex: normal degenerada na malha
// do coelho). Na tela isso era só um pixel preto, mas o desfoque espalharia
// o NaN e formaria um quadrado preto: trocamos por preto antes.
bool Invalido(float x)
{
    return (floatBitsToUint(x) & 0x7F800000u) == 0x7F800000u; // expoente todo em 1
}
vec3 Valido(vec3 c)
{
    return (Invalido(c.r) || Invalido(c.g) || Invalido(c.b)) ? vec3(0.0) : c;
}

void main()
{
    if (modo == 0)
    {
        vec3 c = Valido(texture(imagem, uv).rgb);
        float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
        color = vec4(c * smoothstep(limiar, limiar + 0.6, lum), 1.0);
    }
    else if (modo == 1)
    {
        // Pesos de uma gaussiana (soma 1), amostras a 0, 1, 2, 3 e 4 texels.
        // Os texels ficam a 1.5 texel de distância um do outro para o
        // desfoque cobrir mais área com as mesmas amostras.
        const float peso[5] = float[5](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
        vec3 soma = texture(imagem, uv).rgb * peso[0];
        for (int i = 1; i < 5; ++i)
        {
            soma += texture(imagem, uv + passo * 1.5 * float(i)).rgb * peso[i];
            soma += texture(imagem, uv - passo * 1.5 * float(i)).rgb * peso[i];
        }
        color = vec4(soma, 1.0);
    }
    else
    {
        vec3 c = Valido(texture(imagem, uv).rgb) + intensidade * texture(brilho, uv).rgb;

        // Censura: dentro do disco, cada bloco de pixels vira a média das
        // cores dele (mosaico). O teste usa o centro do bloco, então a borda
        // do disco também fica em degraus, como no The Sims.
        if (censura == 1)
        {
            float b = censura_regiao.w;
            vec2 px    = uv * tela;
            vec2 bloco = (floor(px / b) + 0.5) * b; // centro do bloco
            if (length(bloco - censura_regiao.xy) < censura_regiao.z)
            {
                vec3 soma = vec3(0.0);
                for (int i = 0; i < 4; ++i)
                    for (int j = 0; j < 4; ++j)
                    {
                        vec2 q = bloco + (vec2(i, j) - 1.5) * (b / 4.0);
                        soma += Valido(texture(imagem, q / tela).rgb) + intensidade * texture(brilho, q / tela).rgb;
                    }
                c = soma / 16.0;
            }
        }
        color = vec4(c, 1.0); // a tela limita a 1 (o resto já está em sRGB)
    }
}
