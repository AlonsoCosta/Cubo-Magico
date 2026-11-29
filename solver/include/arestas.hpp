#ifndef ARESTAS_HPP
#define ARESTAS_HPP

#include "cubo.hpp"

#include <array>
#include <cstdint>

// Índice de 6 das 12 arestas, para as pattern databases de arestas (#10).
//
// Por que só 6? Com as 12 arestas seriam 12! * 2^11 ≈ 980 bilhões de estados:
// não cabe na memória. Com 6, o estado é "onde está cada uma dessas 6 peças e
// como está virada", e o resto das arestas é ignorado:
//
//   posições:     12 * 11 * 10 * 9 * 8 * 7 = 665.280 arranjos
//   orientações:  2^6 = 64 (as 6 são livres: as outras 6 arestas compensam
//                 a paridade da soma)
//   total:        665.280 * 64 = 42.577.920 estados (1 byte cada ≈ 41 MB)
//
// Usamos dois grupos, que juntos cobrem todas as arestas (Korf, 1997):
//   grupo 0: peças 0..5  = UR, UF, UL, UB, DR, DF
//   grupo 1: peças 6..11 = DL, DB, FR, FL, BL, BR
//
// indice = indiceArranjo(posições) * 64 + orientações (6 bits)
// O resolvido tem índice 0 no grupo 0, mas não no grupo 1 (lá as peças estão
// nas posições 6..11); por isso o gerador usa indiceArestas(cuboResolvido(), g).

constexpr int NUM_GRUPOS_ARESTAS = 2;
constexpr int ARESTAS_POR_GRUPO = 6;
constexpr uint32_t NUM_ARRANJOS_ARESTAS = 665280;  // 12! / 6!
constexpr uint32_t NUM_ORIENTACOES_ARESTAS = 64;   // 2^6
constexpr uint32_t NUM_ESTADOS_ARESTAS = NUM_ARRANJOS_ARESTAS * NUM_ORIENTACOES_ARESTAS;  // 42.577.920

// Onde estão as 6 peças do grupo. pos[k] e ori[k] se referem à k-ésima peça do
// grupo (peça 6 * grupo + k), não a uma posição do cubo: é o "caminho
// contrário" de Cubo::ep, que diz qual peça está em cada posição.
struct EstadoArestas {
    std::array<uint8_t, ARESTAS_POR_GRUPO> pos;  // posição (0..11) de cada peça
    std::array<uint8_t, ARESTAS_POR_GRUPO> ori;  // orientação (0/1) de cada peça

    bool operator==(const EstadoArestas& outro) const;
    bool operator!=(const EstadoArestas& outro) const;
};

EstadoArestas arestasDoCubo(const Cubo& cubo, int grupo);

// Aplica um movimento só nas 6 peças, com as mesmas tabelas de movimentos.hpp.
EstadoArestas aplicarMovimentoArestas(const EstadoArestas& estado, int movimento);

// Estado <-> número (0..42.577.919).
uint32_t indiceArestas(const EstadoArestas& estado);
uint32_t indiceArestas(const Cubo& cubo, int grupo);
EstadoArestas arestasDoIndice(uint32_t indice);

#endif  // ARESTAS_HPP
