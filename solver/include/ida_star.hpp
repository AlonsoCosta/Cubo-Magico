#ifndef IDA_STAR_HPP
#define IDA_STAR_HPP

#include "cubo.hpp"
#include "heuristica.hpp"
#include "pdb.hpp"

#include <cstdint>
#include <vector>

// Busca da solução ótima (#5).
//
// IDA* (Iterative Deepening A*, Korf 1985) usando a pattern database das
// quinas (#4) como heurística:
//
//     h(estado) = tabela[indiceQuinas(estado)]
//     f(estado) = g + h   (g = movimentos já feitos desde o embaralhado)
//
// Como h nunca exagera (admissível), a primeira solução encontrada é a menor
// (ver o argumento completo em src/ida_star.cpp).

// "Número de Deus" na métrica HTM: nenhum cubo precisa de mais de 20 movimentos.
// Por isso o caminho atual cabe num array de tamanho fixo.
constexpr int PROFUNDIDADE_MAXIMA = 20;

struct OpcoesBusca {
    // Corta sequências que nunca fazem parte de uma solução ótima
    // (mesma face seguida e faces opostas fora de ordem).
    bool podarRedundantes = true;

    // true: cada chamada recursiva recebe uma cópia nova do cubo.
    // false: aplica o movimento no próprio cubo e o desfaz na volta.
    bool copiarEstado = true;
};

struct ResultadoBusca {
    bool encontrou = false;
    std::vector<int> solucao;  // movimentos 0..17 (ver movimentos.hpp)
    uint64_t nos = 0;          // estados visitados (cada chamada da DFS conta 1)
    double segundos = 0.0;     // tempo só da busca, sem carregar a tabela

    // Uma entrada por iteração do IDA*: o limite usado e quantos nós ela visitou.
    std::vector<int> limites;
    std::vector<uint64_t> nosPorIteracao;
};

// Poda de movimentos redundantes. `anterior` é o último movimento do caminho
// (-1 se o caminho está vazio). Devolve false quando `movimento` logo depois
// de `anterior` só gera sequências que têm uma equivalente mais curta ou que
// já é testada em outra ordem.
bool movimentoPermitido(int anterior, int movimento);

// Com a tabela das quinas como heurística (o caso padrão da #5).
ResultadoBusca resolverIdaStar(const Cubo& cubo, const TabelaQuinas& tabela,
                               const OpcoesBusca& opcoes = OpcoesBusca{});

// Com qualquer heurística de heuristica.hpp (#10).
ResultadoBusca resolverIdaStar(const Cubo& cubo, const Heuristica& heuristica,
                               const OpcoesBusca& opcoes = OpcoesBusca{});

// Gabarito para os testes: DFS com limite crescente (0, 1, 2, ...) sem
// heurística e sem poda. Lenta (cresce como 18^k), mas garantidamente ótima.
// Desiste (encontrou = false) se passar de `profundidadeMaxima`.
ResultadoBusca resolverForcaBruta(const Cubo& cubo, int profundidadeMaxima);

#endif  // IDA_STAR_HPP
