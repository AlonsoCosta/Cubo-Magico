#ifndef KOCIEMBA_HPP
#define KOCIEMBA_HPP

#include "cubo.hpp"
#include "ida_star.hpp"

// Resolvedor rápido e sub-ótimo: algoritmo Two-Phase de Kociemba (#19).
//
// Em vez de procurar direto a menor solução (que explode a partir de ~12
// movimentos), divide o problema em dois mais fáceis:
//
//   Fase 1 (G0 -> G1): levar o cubo ao subgrupo G1, em que todas as peças
//     estão orientadas e as 4 arestas do meio (FR, FL, BL, BR) estão na faixa
//     do meio. Usa os 18 movimentos.
//   Fase 2 (G1 -> resolvido): resolver usando só os 10 movimentos que não
//     saem de G1: U, U2, U', D, D2, D', R2, L2, F2, B2.
//
// Cada fase é um IDA* com tabelas pequenas (geradas em memória na primeira
// chamada, ~1 MB cada), então não depende de data/quinas.bin.
//
// A solução encontrada não é necessariamente a menor, mas fica perto (~20 a 24
// movimentos para cubos bem embaralhados) e sai em frações de segundo.

struct OpcoesKociemba {
    // Depois de achar a primeira solução, continua testando soluções da
    // fase 1 mais longas, que às vezes dão um total menor. Para quando passar
    // deste tempo (em segundos) ou quando a solução tiver até `profundidadeAlvo`.
    double tempoMaximo = 0.1;
    int profundidadeAlvo = 0;
};

// Gera as tabelas (se ainda não existirem) e devolve quanto tempo isso levou
// na primeira vez. Chamar antes da busca separa esse tempo do tempo da busca.
double prepararTabelasKociemba();

// `tamanhoFase1`, se não for nulo, recebe quantos dos movimentos da solução
// pertencem à fase 1 (os restantes são da fase 2).
ResultadoBusca resolverKociemba(const Cubo& cubo, const OpcoesKociemba& opcoes = OpcoesKociemba{},
                                int* tamanhoFase1 = nullptr);

// true se o movimento (0..17) é um dos 10 movimentos de G1.
bool movimentoDeG1(int movimento);

#endif  // KOCIEMBA_HPP
