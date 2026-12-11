#ifndef _SALVAMENTO_H
#define _SALVAMENTO_H

// Salvar e carregar a casa (disposição dos móveis + moedas) em um arquivo
// texto, data/casa_salva.txt. F5 salva, F9 carrega.
//
// O arquivo é feito para ser lido (e até editado) à mão: uma linha por
// móvel, com o nome do tipo, a posição, a rotação e o estado dele. Linhas
// começando com # são comentários.
//
//   moedas 150
//   movel MESA -3.500 0.000 2.000 0.0000 0 0 0
//         tipo  x      y     z    rot.  luz_apagada tv_ligada lixo

// true se salvou. Mostra um aviso na tela de qualquer forma.
bool Salvamento_Salvar();

// true se carregou. Se o arquivo não existe ou tem algum erro, a casa atual
// fica como está e aparece um aviso.
bool Salvamento_Carregar();

#endif // _SALVAMENTO_H
