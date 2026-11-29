#ifndef HEURISTICA_HPP
#define HEURISTICA_HPP

#include "arestas.hpp"
#include "cubo.hpp"
#include "pdb.hpp"

#include <algorithm>
#include <array>

// Heurísticas para o IDA* (#10). Todas são admissíveis (nunca exageram), então
// o IDA* acha a solução ótima com qualquer uma; a diferença é quantos nós ele
// precisa visitar até lá.
//
//   ZERO:             h = 0. O IDA* vira uma busca cega (aprofundamento
//                     iterativo puro): o limite sobe de 1 em 1.
//   FORA_DO_LUGAR:    h = ceil(peças fora do lugar / 8). Um movimento mexe em
//                     exatamente 8 peças (4 quinas + 4 arestas), então conserta
//                     no máximo 8 por vez: são precisos pelo menos n/8 movimentos.
//   QUINAS:           h = tabela das quinas (#4).
//   QUINAS_E_ARESTAS: h = max(quinas, arestas do grupo 0, arestas do grupo 1).
//                     Cada uma nunca exagera, então o maior delas também não.
//                     A SOMA poderia exagerar: um mesmo giro mexe em quinas e
//                     arestas ao mesmo tempo e seria contado duas vezes
//                     (ex.: depois de "R", cada tabela diz 1, a soma diria 3).
//
// O modo sub-ótimo do IDA* (#23, ver ida_star.hpp) usa justamente essa soma,
// h = distanciaQuinas + distanciaArestas, que só existe para QUINAS e
// QUINAS_E_ARESTAS (as que separam quinas de arestas).

enum class TipoHeuristica { ZERO, FORA_DO_LUGAR, QUINAS, QUINAS_E_ARESTAS };

inline const char* nomeHeuristica(TipoHeuristica tipo) {
    switch (tipo) {
        case TipoHeuristica::ZERO: return "zero";
        case TipoHeuristica::FORA_DO_LUGAR: return "fora";
        case TipoHeuristica::QUINAS: return "quinas";
        case TipoHeuristica::QUINAS_E_ARESTAS: return "completa";
    }
    return "?";
}

// Uma peça está "fora do lugar" se não está na sua posição ou está virada.
inline int arestasForaDoLugar(const Cubo& cubo) {
    int fora = 0;
    for (int i = 0; i < NUM_ARESTAS; ++i) {
        fora += (cubo.ep[i] != i || cubo.eo[i] != 0) ? 1 : 0;
    }
    return fora;
}

inline int pecasForaDoLugar(const Cubo& cubo) {
    int fora = arestasForaDoLugar(cubo);
    for (int i = 0; i < NUM_QUINAS; ++i) {
        fora += (cubo.cp[i] != i || cubo.co[i] != 0) ? 1 : 0;
    }
    return fora;
}

struct Heuristica {
    TipoHeuristica tipo = TipoHeuristica::QUINAS;
    const TabelaQuinas* quinas = nullptr;                      // QUINAS e QUINAS_E_ARESTAS
    std::array<const TabelaArestas*, NUM_GRUPOS_ARESTAS> arestas{};  // QUINAS_E_ARESTAS

    int operator()(const Cubo& cubo) const {
        switch (tipo) {
            case TipoHeuristica::ZERO:
                return 0;
            case TipoHeuristica::FORA_DO_LUGAR:
                return (pecasForaDoLugar(cubo) + 7) / 8;
            case TipoHeuristica::QUINAS:
                return quinas->distancia(cubo);
            case TipoHeuristica::QUINAS_E_ARESTAS:
                return std::max(distanciaQuinas(cubo), distanciaArestas(cubo));
        }
        return 0;
    }

    // true para QUINAS e QUINAS_E_ARESTAS: só elas têm as duas partes abaixo.
    bool separaQuinasEArestas() const {
        return tipo == TipoHeuristica::QUINAS || tipo == TipoHeuristica::QUINAS_E_ARESTAS;
    }

    int distanciaQuinas(const Cubo& cubo) const { return quinas->distancia(cubo); }

    // QUINAS_E_ARESTAS: max(arestas do grupo 0, arestas do grupo 1).
    // QUINAS: ceil(arestas fora do lugar / 4), sem tabela. Um movimento mexe em
    // exatamente 4 arestas, então conserta no máximo 4 por vez.
    int distanciaArestas(const Cubo& cubo) const {
        if (tipo == TipoHeuristica::QUINAS_E_ARESTAS) {
            const int a0 = arestas[0]->distancia(indiceArestas(cubo, 0));
            const int a1 = arestas[1]->distancia(indiceArestas(cubo, 1));
            return std::max(a0, a1);
        }
        return (arestasForaDoLugar(cubo) + 3) / 4;
    }
};

#endif  // HEURISTICA_HPP
