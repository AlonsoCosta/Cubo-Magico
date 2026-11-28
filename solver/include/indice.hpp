#ifndef INDICE_HPP
#define INDICE_HPP

#include "cubo.hpp"

#include <array>
#include <cstdint>

// Conversão estado das quinas <-> número, usada pela pattern database (#4).
//
// indice = indicePermutacao(cp) * NUM_ORIENTACOES_QUINAS + indiceOrientacao(co)
//
//  - Permutação (0..40.319): código de Lehmer das 8 quinas, lido no sistema
//    fatorial. A permutação identidade vale 0.
//  - Orientação (0..2.186): co[0..6] lidos como um número em base 3. A 8ª
//    orientação não entra no índice: ela é determinada pelas outras 7, pois a
//    soma das orientações é sempre múltipla de 3.
//
// O cubo resolvido tem índice 0.

constexpr uint32_t NUM_PERMUTACOES_QUINAS = 40320;  // 8!
constexpr uint32_t NUM_ORIENTACOES_QUINAS = 2187;   // 3^7
constexpr uint32_t NUM_ESTADOS_QUINAS = NUM_PERMUTACOES_QUINAS * NUM_ORIENTACOES_QUINAS;  // 88.179.840

// Apenas a parte das quinas de um cubo (mesma semântica de Cubo::cp e Cubo::co).
struct EstadoQuinas {
    std::array<uint8_t, NUM_QUINAS> cp;
    std::array<uint8_t, NUM_QUINAS> co;

    bool operator==(const EstadoQuinas& outro) const;
    bool operator!=(const EstadoQuinas& outro) const;
};

EstadoQuinas quinasDoCubo(const Cubo& cubo);

// Aplica um movimento (0..17) apenas nas quinas, sem montar um Cubo inteiro.
// Usa as mesmas tabelas de movimentos.hpp (semântica "pull"), ignorando ep/eo:
//   novo.cp[i] = atual.cp[tabela.cp[i]]
//   novo.co[i] = (atual.co[tabela.cp[i]] + tabela.co[i]) % 3
EstadoQuinas aplicarMovimentoQuinas(const EstadoQuinas& quinas, int movimento);

// Permutação <-> número (0..40.319).
uint32_t indicePermutacao(const std::array<uint8_t, NUM_QUINAS>& cp);
std::array<uint8_t, NUM_QUINAS> permutacaoDoIndice(uint32_t indice);

// Orientação <-> número (0..2.186). A volta reconstrói co[7].
uint32_t indiceOrientacao(const std::array<uint8_t, NUM_QUINAS>& co);
std::array<uint8_t, NUM_QUINAS> orientacaoDoIndice(uint32_t indice);

// Estado das quinas <-> número (0..88.179.839).
uint32_t indiceQuinas(const EstadoQuinas& quinas);
uint32_t indiceQuinas(const Cubo& cubo);
EstadoQuinas quinasDoIndice(uint32_t indice);

#endif  // INDICE_HPP
