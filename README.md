# The Simsmulator

Trabalho final de Fundamentos de Computação Gráfica (INF01047, INF/UFRGS), feito por
**Karina Ribeiro Martins** (00590451) e **Antônio Augusto Specht** (00595092).

A ideia foi recriar o jeitão do The Sims 1: uma casinha vista de cima, com as paredes
recortadas para dar pra ver dentro dos cômodos, e uma personagem que precisa comer, dormir,
ir ao banheiro, tomar banho e se divertir. Você manda ela fazer as coisas clicando nos
móveis, decora a casa no modo decoração e ganha moedas numa corrida de carro que acontece
como evento bônus. Se ninguém cuidar dela, ela morre e o jogo acaba.

![Casa de dia, com as sombras do sol](images/readme/casa_de_dia.jpg)

![A mesma casa à noite, com as luminárias acesas](images/readme/casa_a_noite.jpg)

| Evento bônus | Fim de jogo |
| --- | --- |
| ![Corrida de carro](images/readme/corrida.jpg) | ![Tela de fim de jogo](images/readme/fim_de_jogo.jpg) |


## Como jogar

O jogo começa às 8h do dia 1. O relógio anda sozinho (1 segundo real é 1 minuto no jogo) e as
seis necessidades da personagem (fome, energia, bexiga, higiene, conforto e diversão) vão
caindo. Quando alguma zera, a saúde começa a cair, e com a saúde em zero ela morre. Ficar
parada à toa também cobra seu preço: depois de uma hora do jogo sem fazer nada, as
necessidades passam a cair cada vez mais rápido, até o dobro.

Pra cuidar dela, clique num móvel e escolha uma ação: geladeira para comer, cama para dormir,
chuveiro para tomar banho, vaso, pia, sofá, TV... O balcão da cozinha serve para cozinhar, que
demora mais que pegar algo na geladeira mas mata a fome de vez. No sofá dá para sentar, ler um
livro ou tirar um cochilo. Clicando no chão aparece a opção "Vir aqui". Comer, cozinhar e ver TV
deixam lixo pela casa, que precisa ir para a lixeira e depois para a lixeira da rua.

O humor também pesa: de péssimo humor, ela se recusa a dirigir, cozinhar e mexer no lixo até
que alguém cuide das necessidades dela. E quando a energia está quase no fim, ela anda devagar,
mesmo no passo rápido.

As moedas saem da corrida (clique no carro vermelho estacionado na rua e escolha "Dirigir") e
das missões do painel no canto superior direito. Com elas você compra móveis na loja do modo
decoração. A última missão é deixar a casa valendo 2000 moedas.

### Teclas e mouse

**Na casa**

| Tecla / mouse | O que faz |
| --- | --- |
| Clique esquerdo | Em um móvel: menu de ações. No chão: "Vir aqui". Na personagem: a câmera passa a seguir ela |
| Botão direito (segurando) | Gira a câmera |
| Rodinha | Zoom |
| W A S D | Move a câmera (câmera da casa e câmera livre) |
| Espaço / Ctrl | Sobe / desce (câmera livre) |
| C | Troca de câmera: casa, personagem, livre (a troca é animada por uma curva de Bézier) |
| F | Passo rápido: a personagem anda 1,75x mais rápido (e cansa mais) |
| V | Paredes recortadas ou altas |
| G | Liga/desliga as sombras do sol |
| B | Liga/desliga o bloom (o brilho em volta das luzes) |
| T | Velocidade do tempo: 1x, 10x ou 60x |
| Tab | Entra/sai do modo decoração |
| F5 | Salva a casa (móveis e moedas) em `data/casa_salva.txt` |
| F9 | Carrega a casa salva |
| N | Recomeça do zero depois do fim de jogo |
| P / O | Projeção perspectiva / ortográfica |
| H | Esconde/mostra os textos de ajuda |
| R | Recarrega os shaders |
| Esc | Fecha um menu, cancela o móvel na mão ou sai do jogo |

**No modo decoração** (Tab)

| Tecla / mouse | O que faz |
| --- | --- |
| Clique em um móvel | Pega o móvel. Ele segue o mouse pelo chão |
| Clique de novo | Solta o móvel (só se ele estiver verde; vermelho quer dizer que está batendo em algo) |
| Q / E | Gira o móvel 90 graus |
| Delete | Vende o móvel que está na mão (pela metade do preço) |
| Esc | Cancela: o móvel volta para onde estava |
| Catálogo à direita ou 0 a 9 | Compra um móvel novo, que já aparece na mão |

**Na corrida**

| Tecla | O que faz |
| --- | --- |
| A / D ou setas | Desvia para os lados |
| W / S | Acelera / freia |
| 1 a 6 | Durante a contagem: troca o cenário (sol, entardecer, noite, chuva, neblina, rush) |
| Esc | Encerra a corrida |
| Enter | Volta pra casa quando a corrida termina |


## Como compilar

As instruções completas para Linux, Windows e macOS estão em [COMPILACAO.md](COMPILACAO.md).
No Linux, com as bibliotecas instaladas, basta rodar na pasta do projeto:

```bash
cmake --workflow --preset configure-build-run
```

ou `make` e depois `make run`. No Windows também dá pra usar o `compilar.ps1`. O executável
vai para `bin/Linux` (ou `bin/Release`) e precisa ser rodado de dentro dessa pasta, porque os
caminhos das texturas e dos modelos são relativos a ela (`../../data/...`).

Precisa de uma placa de vídeo com OpenGL 3.3. O shader principal usa 12 unidades de textura,
dentro do limite de 16 que o OpenGL 3.3 garante (o macOS não passa disso).


## Como cada requisito foi feito

**Malhas poligonais complexas.** Os móveis são do Furniture Kit da Kenney, convertidos por
`tools/converter_modelos.py` e separados por material. A personagem é uma malha com esqueleto
(Quaternius), e em cima da mesa fica o coelho (`bunny.obj`) do código base. Os enfeites ficam
apoiados em cima de outros móveis, como a estátua e o vaso de planta sobre a mesa.

**Transformações controladas pelo usuário.** No modo decoração o jogador translada os móveis
com o mouse e gira com Q/E. Cada móvel guarda só a posição e a rotação, e a matriz dele é
montada a partir disso (`MatrizDoMovel` em `cena.cpp`). A escala não muda.

**Câmeras.** Tem a câmera da casa (orbita em volta de um ponto, estilo The Sims), a câmera
look-at que segue a personagem e uma câmera livre. Fica tudo em `camera.cpp`.

**Instâncias.** As três cadeiras da mesa são o mesmo modelo desenhado com matrizes diferentes,
e o mesmo vale para tudo que é comprado na loja e para as árvores e arbustos do jardim.

**Testes de intersecção.** Estão em `collisions.cpp`: AABB com AABB (um móvel não pode ser
solto em cima de outro), esfera com AABB (a personagem não atravessa paredes nem móveis), raio
com AABB e raio com plano (o clique do mouse).

**Iluminação.** Por fragmento, com Lambert nas paredes, pisos, grama e tecidos e Blinn-Phong na
cerâmica, no metal (maçanetas, geladeira), na tela da TV e na madeira envernizada. A estátua
usa Gouraud (calculado no vertex shader) para mostrar a diferença. A luz vem do sol (ou da lua)
e das luminárias, que são luzes pontuais e só iluminam o próprio cômodo. O sol anda conforme o
relógio do jogo, então a cena passa por manhã, tarde, pôr do sol e noite.

**Texturas.** Todo objeto tem textura. Pisos e paredes usam uma projeção planar que repete a
imagem conforme o tamanho real da peça, para não esticar. Os modelos e a personagem usam as
coordenadas UV deles.

**Curva de Bézier.** Toda troca de câmera (tecla C) é uma Bézier cúbica: P0 é onde a câmera
está, P3 é onde ela vai parar, e P1 e P2 ficam a 1/3 e 2/3 do caminho, só que levantados e
afastados, para a câmera fazer um arco por cima da casa em vez de atravessar as paredes.

**Animação com delta t.** Tudo que se mexe usa o tempo entre um quadro e outro: a caminhada
e as animações da personagem, as câmeras, as portas que abrem sozinhas, o relógio, o ciclo do
dia, os carros na rua, os pássaros e a corrida.

### Funcionalidade extra: mouse picking

É o que faz o jogo ser jogável só com o mouse. A posição do cursor (em pixels) vira
coordenadas normalizadas da tela, e com a inversa de `projection * view` desfazemos a projeção
em duas profundidades diferentes. Os dois pontos que saem dali formam um raio no mundo, saindo
da câmera e passando pelo pixel do cursor (`RaioDoCursor` em `main.cpp`). Esse raio é testado
contra as caixas dos móveis, para saber em qual móvel o jogador clicou, e contra o plano do
chão (y = 0), para saber o ponto do "Vir aqui" e por onde o móvel deve andar no modo decoração.

### O que fizemos além do SPEC

**Sombras com shadow mapping.** No SPEC a gente tinha colocado as sombras nas limitações,
achando que não ia dar tempo. Acabou dando. A cada quadro a cena é desenhada primeiro do ponto
de vista do sol, com projeção ortográfica, guardando só a profundidade numa textura de
2048x2048 (`sombras.cpp`). No desenho normal, cada ponto é levado para o espaço do sol e
comparado com essa textura: se tem algo mais perto do sol, o ponto está na sombra e perde a luz
do sol (as lâmpadas continuam iluminando). Para as bordas não ficarem serrilhadas fazemos a
média de 9 comparações vizinhas (PCF). Para uma superfície não fazer sombra nela mesma usamos
um pequeno deslocamento na direção da normal e o `glPolygonOffset`. O mapa cobre só a região em
volta de onde a câmera está olhando, e anda junto com ela em passos de um texel inteiro, se não
as bordas das sombras ficam tremendo quando a câmera se mexe. Para o sol, as paredes aparecem
sempre inteiras, mesmo quando estão recortadas na tela, então a sombra delas cai dentro da casa
como cairia de verdade.

Para caber o mapa de sombra sem passar das 16 unidades de textura, juntamos as 7 texturas
pequenas da casa (pisos, paredes, madeira e tecidos) num único texture array.

**Salvar e carregar a casa.** F5 grava os móveis (tipo, posição, rotação, luz acesa ou não, TV
ligada, lixo) e as moedas em `data/casa_salva.txt`, um arquivo texto que dá pra abrir e até
editar à mão. F9 carrega. Se o arquivo tiver algum erro, a casa atual não é mexida e aparece um
aviso dizendo a linha do problema. As moedas vão junto para não dar pra vender tudo, carregar
de novo e sair no lucro.

**Fim de jogo.** Quando a saúde zera, a personagem cai e, logo depois, aparece a tela de fim de
jogo com a causa da morte, quanto tempo ela sobreviveu, o recorde da sessão, as missões
concluídas e o valor da casa. N recomeça tudo do zero.

**Cenários da corrida.** A corrida não é sempre igual. Se no relógio da casa for noite, ela
acontece de noite, com a pista iluminada só pelos faróis (dois holofotes, que iluminam apenas
dentro de um cone apontado para a frente do carro) e pelos postes (luz em cone para baixo), e
com as janelas das casas acesas. No fim da tarde ela é
no entardecer, com o sol baixo de frente. De dia o clima é sorteado: sol, chuva (gotas caindo,
relâmpagos e o carro escorregando nas curvas), neblina (visão de uns 30 m) ou hora do rush
(carros lentos em duas faixas). Os cenários mais difíceis dão um bônus de 10% a 30% sobre as
moedas. As sombras do shadow map também funcionam na corrida e seguem a luz de
cada cenário: compridas no entardecer, suaves com o céu nublado da chuva e da neblina.

**Trânsito que dirige como gente.** Os carros lentos da estrada não travam mais quando
encontram algo na frente. Ao nascer, cada um reserva o trecho da faixa que vai percorrer até o
jogador passar por ele, e as linhas de obstáculos geradas depois não usam esse trecho. Para o
que não dá para prever (como os destroços que o próprio jogador espalha), eles reagem: atrás de
outro carro mais lento, acompanham a velocidade dele mantendo distância; diante de algo parado,
dão seta e trocam de faixa, mas só se a faixa do lado estiver livre e o jogador não vier
vindo por ela. Se não der, freiam aos poucos, com as luzes de freio acesas, e esperam.

**Empurrar entulho custa caro.** Antes, o carro empurrava qualquer quantidade de destroços sem
perder velocidade. Agora cada objeto arrastado resiste com o próprio atrito (mu vezes massa
vezes g), e o motor tem potência limitada: como potência é força vezes velocidade, quanto mais
coisa na frente, menor a velocidade que ele consegue manter. Doze caixas deixam o carro a uns 20
km/h. Um carro destruído na frente passa do limite de aderência dos pneus: as rodas patinam e o
carro para, até o jogador desviar para o lado.

**Partículas.** Um sistema simples de partículas (`particulas.cpp`): cada uma tem posição,
velocidade e tempo de vida, sofre gravidade e arrasto do ar e pode quicar no chão. Elas são
desenhadas como quadrados sempre virados para a câmera (billboards), com a borda suavizada no
fragment shader. A fumaça e o vapor são transparentes e desenhados de trás para a frente; as
faíscas somam luz. Aparecem nas batidas da corrida (faíscas e fumaça), nos pneus patinando
quando o carro fica preso no entulho, nos respingos da chuva, na água do chuveiro e no vapor da
panela. As gotas viram riscos esticados na direção do movimento.

**Céu na corrida e reflexos.** A corrida agora usa o mesmo domo com os panoramas de céu da casa:
nuvens de dia, céu alaranjado no entardecer e estrelas à noite, girados para o sol pintado na
foto bater com a direção da luz do cenário. Na chuva e na neblina o céu quase some na névoa. O
mesmo céu aparece refletido na lataria dos carros, nos vidros e na pista molhada
(environment mapping): o shader lê o panorama na direção refletida e mistura com o termo de
Fresnel de Schlick, então a superfície reflete pouco vista de frente e muito vista de lado.

**Bloom.** A cena é desenhada num framebuffer de ponto flutuante (que guarda cores acima do
branco) com antisserrilhado. Depois o MSAA é resolvido, o que passa do limiar de brilho é
separado em meia resolução, desfocado com um filtro gaussiano separável e somado de volta à
imagem (`bloom.cpp`). As luzes (faróis, postes, janelas, lanternas) ganham uma intensidade maior
que 1 na cena, então só elas "vazam" brilho; a interface é desenhada depois, sem bloom.

**Censura no banho e no vaso.** Como no The Sims, a personagem aparece pixelizada enquanto toma
banho ou usa o vaso. O centro do corpo dela é projetado para a tela (com as mesmas matrizes de
projeção e de câmera), e no mesmo passo de pós-processamento do bloom os pixels dentro desse
disco viram um mosaico: cada bloco recebe a média das cores dele. Funciona também com o bloom
desligado.

Também entraram o evento bônus da corrida, a loja de móveis com missões, o lixo, a vizinhança
com trânsito e pássaros e o céu com panoramas de dia, entardecer e noite.


## Organização do código

| Arquivo | O que tem |
| --- | --- |
| `main.cpp` | Janela, laço principal, teclado e mouse, HUD |
| `recursos.cpp` | Carregar modelos .obj, texturas e shaders (código base da disciplina) |
| `cena.cpp`, `cenario.cpp` | A casa, os móveis, o jardim, a vizinhança, o ciclo do dia |
| `personagem.cpp`, `esqueleto.cpp` | A personagem: ações, caminho (A*), animação esquelética |
| `necessidades.cpp`, `missoes.cpp`, `loja.cpp` | Necessidades, relógio, missões, moedas e loja |
| `decoracao.cpp`, `menu.cpp`, `ui.cpp` | Modo decoração, menu de ações, interface 2D |
| `camera.cpp`, `collisions.cpp` | Câmeras (com a Bézier) e testes de intersecção |
| `corrida.cpp`, `corrida_desenho.cpp` | Evento bônus: lógica e física / desenho e HUD |
| `ambiente.cpp` | Trânsito na rua e pássaros em volta da casa |
| `sombras.cpp`, `bloom.cpp`, `particulas.cpp` | Shadow mapping, bloom e partículas |
| `salvamento.cpp` | Salvar e carregar a casa |
| `shader_*.glsl` | Shaders: principal, céu, bloom |


## Limitações

Só existe uma personagem, sem outros Sims nem visitas. O jardim é mais simples que o do vídeo
de referência. As interações com os objetos não são fisicamente exatas: a personagem vai até o
móvel e faz a animação, mas não pega de verdade as coisas na mão. As sombras vêm só do sol e da
lua; as luminárias não fazem sombra.


## Quem fez o quê

**Karina** montou a cena da casa com as texturas e a iluminação, as câmeras, a personagem e as
ações dela, o modo decoração com o mouse picking, o jardim, a personagem animada com esqueleto,
os modelos 3D dos móveis, a loja e as missões.

**Augusto** fez o evento bônus da corrida (com as texturas e a física dos objetos; a Karina
integrou ele à versão atual do jogo), corrigiu a iluminação e a física da personagem, fez a vizinhança e a
ambientação, o sistema de lixo e, no fim, as sombras, o salvamento da casa e a tela de fim de
jogo.

O SPEC foi escrito pelos dois.


## Uso de ferramentas de IA
Na reta final usamos o Claude Code (Anthropic) para implementar o shadow mapping, o salvamento
da casa, a tela de fim de jogo, os cenários da corrida, as partículas, os reflexos, o bloom e as
ações novas, para reorganizar o código em mais arquivos e para fazer a estrutura do relatório.
Nós realmente testamos o limite da IA durante a resolução do trabalho, mas também aprendemos a construir prompts melhores que nos levaram ao resultado desejado mais rápido. No geral, nossa experiência foi boa com poucos momentos onde a IA não conseguiu nos ajudar com alguma coisa. 


## Créditos

Todas as texturas e modelos são de domínio público (CC0), menos o vestido e as sandálias da
personagem, que vieram de modelos gratuitos do CGTrader. A lista completa, com links, está em
[data/FONTES.txt](data/FONTES.txt): texturas hand-painted do OpenGameArt, materiais do
ambientCG, móveis da Kenney e a personagem e as animações do Quaternius.
